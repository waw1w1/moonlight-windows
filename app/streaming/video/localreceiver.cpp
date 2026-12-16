#include "localreceiver.h"
#include <Limelight.h>

#include <algorithm>
#include <chrono>
#include <system_error>

namespace LocalUpdate {
namespace {
constexpr uint64_t CommitTimeoutUs = 180000;
constexpr uint64_t OutputTimeoutUs = 80000;
constexpr uint64_t SecondUs = 1000000;
}

Receiver::~Receiver()
{
    stop();
}

void Receiver::configure(MoonbeamFeatures& features)
{
    m_Format.version = features.localVersion;
    m_Format.patternVersion = features.patternVersion;
    m_StatsVersion = features.statsVersion;
    features.context = this;
    features.receiveUpdate = [](void* context, const uint8_t* data, int length) {
        static_cast<Receiver*>(context)->receive(data, size_t(length));
    };
}

bool Receiver::start(unsigned width, unsigned height, std::function<void()> wakeRenderer)
{
    if (!MoonbeamCanUpdate() || !wakeRenderer || !width || !height || width > 65535 || height > 65535) return false;
    std::lock_guard<std::mutex> lock(m_Lock);
    if (m_Running) return false;
    m_Format.width = width;
    m_Format.height = height;
    m_WakeRenderer = std::move(wakeRenderer);
    m_Running = true;
    try {
        m_Worker = std::thread(&Receiver::run, this);
    } catch (const std::system_error&) {
        m_Running = false;
        m_WakeRenderer = {};
        return false;
    }
    return true;
}

void Receiver::stop()
{
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        if (!m_Running) return;
        resetLocked({});
        m_Running = false;
        m_Redraw = false;
        m_Changed.notify_one();
    }
    m_Worker.join();
    m_WakeRenderer = {};
    m_Stats = {};
}

void Receiver::resetLocked(Receipt failed)
{
    if (m_Ready) {
        const auto& picture = m_Staged ? m_Staged : m_Shown;
        if (!failed.sequence || !failed.base)
            failed = picture ? Receipt{picture->sequence, picture->base} : Receipt{0, m_Displayed};
        m_Reset = failed;
        ++m_Stats.resets;
        m_Redraw |= bool(picture);
    }
    ++m_Generation;
    m_Ready = false;
    m_Rate = -1.;
    m_Displayed = m_Submitted = m_Latest = 0;
    m_LastOutput = m_LastVideo = 0;
    m_OutputDeadline = m_DrawDeadline = m_BaseDeadline = 0;
    m_Applied.reset();
    m_Incoming.reset();
    m_Assembler.clear();
    m_Staged.reset();
    m_Shown.reset();
    m_Drawing.reset();
    m_History.fill({});
    m_Cursor = 0;
    m_Changed.notify_one();
}

void Receiver::invalidate()
{
    std::lock_guard<std::mutex> lock(m_Lock);
    if (m_Ready) resetLocked({});
}

void Receiver::hostColorChanged(bool hdr)
{
    std::lock_guard<std::mutex> lock(m_Lock);
    // A metadata refresh within the same color mode keeps the reference.
    if (m_Ready && m_Format.hdr != hdr) resetLocked({});
}

void Receiver::submitted(uint32_t frame)
{
    std::lock_guard<std::mutex> lock(m_Lock);
    m_Submitted = frame;
    m_LastOutput = LiGetMicroseconds();
    if (!m_OutputDeadline && m_Shown && m_Shown->visible() && newer(frame, m_Displayed)) {
        m_OutputDeadline = m_LastOutput + OutputTimeoutUs;
        m_Changed.notify_one();
    }
}

void Receiver::videoPresented(uint32_t frame, uint64_t inputUs, Color color)
{
    const uint64_t now = LiGetMicroseconds();
    std::lock_guard<std::mutex> lock(m_Lock);
    if (!m_Running) return;
    const bool hdr = color == Color::Hdr;
    if (!frame || color == Color::Blocked || (hdr && m_Format.version != 4)) {
        if (m_Ready) resetLocked({});
        return;
    }
    if (m_Ready && m_Format.hdr != hdr) resetLocked({});
    if (m_Ready && !newer(frame, m_Displayed)) return;
    if (inputUs && inputUs <= now) m_Stats.video.add(now - inputUs);
    m_Displayed = frame;
    m_LastVideo = now;
    m_OutputDeadline = 0;
    m_Shown.reset();
    m_Drawing.reset();
    if (m_Cursor) {
        m_History.fill({});
        m_Cursor = 0;
    }
    if (!m_Ready) {
        m_Ready = true;
        m_Format.hdr = hdr;
        m_NextReady = now;
        m_Rate = 0.;
        m_Changed.notify_one();
    }
    if (m_Staged && !newer(m_Staged->base, frame)) {
        m_BaseDeadline = 0;
        if (m_Staged->base == frame) {
            // Subtract only time actually spent waiting for this video base.
            m_BaseWait = m_StagedAt <= now && m_StagedAt >= m_Staged->firstUs ? now - m_StagedAt : 0;
            m_DrawDeadline = now + CommitTimeoutUs;
            m_Redraw = true;
        } else {
            m_Staged.reset();
            ++m_Stats.replaced;
            m_DrawDeadline = 0;
        }
        m_Changed.notify_one();
    }
}

Picture Receiver::acquire(uint32_t frame)
{
    std::lock_guard<std::mutex> lock(m_Lock);
    if (!m_Ready || frame != m_Displayed) return {};
    m_Drawing = m_Staged && m_Staged->base == frame ? m_Staged : m_Shown;
    m_DrawWait = m_BaseWait;
    return m_Drawing;
}

void Receiver::presented(const Picture& picture, bool success)
{
    const auto now = LiGetMicroseconds();
    std::lock_guard<std::mutex> lock(m_Lock);
    if (!m_Ready || !picture || picture != m_Drawing) return;
    m_Drawing.reset();
    if (!success) {
        resetLocked({picture->sequence, picture->base});
        return;
    }
    if (m_Shown && !newer(picture->sequence, m_Shown->sequence)) return;
    // Another snapshot can replace the staged one during Present(). The one
    // actually submitted is the only one eligible for reference and ACK.
    if (picture == m_Staged) {
        m_Staged.reset();
        m_DrawDeadline = 0;
    }
    m_Shown = picture;
    if (m_Format.version >= 2) m_History[m_Cursor++ % m_History.size()] = picture->reusable() ? picture : nullptr;
    if (!picture->visible()) m_OutputDeadline = 0;
    else if (!m_OutputDeadline && m_Submitted && newer(m_Submitted, m_Displayed))
        m_OutputDeadline = now + OutputTimeoutUs;
    ++m_Stats.drawn;
    const auto elapsed = now >= picture->firstUs ? now - picture->firstUs : 0;
    m_Stats.patches.add(elapsed);
    m_Stats.work.add(elapsed - std::min(elapsed, m_DrawWait));
    m_Applied = Receipt{picture->sequence, picture->base};
    m_Changed.notify_one();
}

void Receiver::receive(const uint8_t* data, size_t length)
{
    const auto now = LiGetMicroseconds();
    std::lock_guard<std::mutex> lock(m_Lock);
    if (!m_Ready) return;
    try {
        auto complete = m_Assembler.receive(m_Format, data, length, m_Displayed, now);
        if (complete) {
            ++m_Stats.received;
            if (m_Incoming) {
                if (m_Incoming->sequence == complete->sequence) return;
                ++m_Stats.replaced;
            }
            m_Incoming = std::move(complete);
        }
        m_Changed.notify_one();
    } catch (const std::exception&) {
        // A late, malformed retry must not tear down a newer reference.
        const Receipt failed{length >= 8 ? u32(data + 4) : 0, length >= 12 ? u32(data + 8) : 0};
        if ((failed.base && newer(m_Displayed, failed.base)) ||
            (failed.sequence && m_Latest && !newer(failed.sequence, m_Latest))) return;
        resetLocked(failed);
    }
}

void Receiver::stageLocked(Picture picture, uint64_t now)
{
    if (m_Staged && m_Staged != m_Drawing) ++m_Stats.replaced;
    m_Staged = std::move(picture);
    m_Latest = m_Staged->sequence;
    m_StagedAt = now;
    m_BaseWait = 0;
    if (m_Staged->base == m_Displayed) {
        m_BaseDeadline = 0;
        if (!m_DrawDeadline) m_DrawDeadline = now + CommitTimeoutUs;
        m_Redraw = true;
    } else {
        m_DrawDeadline = 0;
        if (!m_BaseDeadline) m_BaseDeadline = now + CommitTimeoutUs;
    }
}

void Receiver::Latencies::add(uint64_t us)
{
    if (count < values.size()) values[count] = uint32_t(std::min<uint64_t>(10000000, us));
    ++count;
}

void Receiver::Latencies::summarize(uint32_t* fields)
{
    const auto n = std::min<size_t>(count, values.size());
    if (!n) return;
    uint64_t sum = 0;
    for (size_t i = 0; i < n; ++i) sum += values[i];
    std::sort(values.begin(), values.begin() + n);
    fields[0] = uint32_t((sum + n / 2) / n);
    fields[1] = values[(95 * n - 1) / 100];
}

void Receiver::sendSample(Stats& sample, uint32_t durationMs)
{
    if (!m_StatsVersion) return;
    uint32_t fields[] = {
        m_StatsVersion, ++m_StatsSequence, durationMs, sample.received, sample.drawn,
        sample.patches.count, sample.applied, sample.ready, sample.resets, UINT32_MAX,
        0, 0, sample.video.count, 0, 0, sample.replaced
    };
    if (m_StatsVersion == 2) {
        fields[6] = fields[7] = 0;
        sample.work.summarize(fields + 6);
    }
    sample.patches.summarize(fields + 10);
    sample.video.summarize(fields + 13);
    MoonbeamSendUpdateStats(fields);
}

void Receiver::run()
{
    // Never call into ENet or the video queue while holding m_Lock. A control
    // callback may be posting a fragment while the device is being recreated.
    std::unique_lock<std::mutex> lock(m_Lock);
    uint64_t window = LiGetMicroseconds();
    const auto send = [this, &lock](uint32_t type, Receipt receipt) {
        const auto width = m_Format.width, height = m_Format.height;
        lock.unlock();
        MoonbeamSendUpdateStatus(type, receipt.sequence, receipt.base, width, height);
        lock.lock();
    };
    for (;;) {
        if (m_Reset) {
            const auto failed = *m_Reset;
            m_Reset.reset();
            send(MB_RESET, failed);
            continue;
        }
        if (!m_Running) return;
        const auto now = LiGetMicroseconds();
        uint64_t wake = window + SecondUs;
        for (const auto deadline : {m_OutputDeadline, m_DrawDeadline, m_BaseDeadline}) {
            if (deadline) wake = std::min(wake, deadline);
        }
        if (wake <= now) {
            if (now - window < SecondUs) {
                resetLocked({});
                continue;
            }
            Stats sample = m_Stats;
            m_Stats = {};
            const auto duration = uint32_t((now - window) / 1000);
            m_Rate = m_Ready || sample.drawn ? sample.drawn * 1000. / duration : -1.;
            window = now;
            lock.unlock();
            sendSample(sample, duration);
            lock.lock();
            continue;
        }
        if (m_Applied) {
            auto receipt = *m_Applied;
            m_Applied.reset();
            ++m_Stats.applied;
            send(MB_APPLIED, receipt);
            continue;
        }
        if (m_Ready) {
            if (m_NextReady <= now) {
                // Silence on a static desktop is normal. A newer video output
                // waiting on a stuck renderer must retire the old base.
                if (m_LastOutput > m_LastVideo + 10000 && now - m_LastVideo > CommitTimeoutUs &&
                    newer(m_Submitted, m_Displayed)) {
                    resetLocked({});
                    continue;
                }
                m_NextReady = now + SecondUs;
                ++m_Stats.ready;
                send(MB_READY, {m_Format.hdr ? 1u : 0u, m_Displayed});
                continue;
            }
            wake = std::min(wake, m_NextReady);
            if (auto request = m_Assembler.pending(m_Displayed, now)) {
                if (request->dueUs <= now) {
                    lock.unlock();
                    MoonbeamSendUpdateStatus(MB_MISSING, request->sequence, request->base, request->mask, 0);
                    lock.lock();
                    continue;
                }
                wake = std::min(wake, request->dueUs);
            }
        }
        if (m_Redraw) {
            m_Redraw = false;
            lock.unlock();
            m_WakeRenderer();
            lock.lock();
            continue;
        }
        if (m_Incoming) {
            auto update = std::move(m_Incoming);
            if (newer(m_Displayed, update->base)) {
                ++m_Stats.replaced;
                continue;
            }
            if (m_Shown && m_Shown->sequence == update->sequence && m_Shown->base == update->base) {
                m_Applied = Receipt{update->sequence, update->base};
                continue;
            }
            if (m_Latest && !newer(update->sequence, m_Latest)) {
                if (update->sequence != m_Latest) ++m_Stats.replaced;
                continue;
            }
            Picture reference, decoded;
            if (update->reference) {
                for (const auto& saved : m_History) {
                    if (saved && saved->sequence == update->reference && saved->base == update->base) {
                        reference = saved;
                        break;
                    }
                }
            }
            const auto generation = m_Generation;
            lock.unlock();
            try {
                decoded = update->decode(reference);
            } catch (const std::exception&) {
                // A malformed or uncommitted reference needs a fresh video base.
            }
            lock.lock();
            if (!m_Ready || generation != m_Generation) continue;
            if (newer(m_Displayed, update->base)) ++m_Stats.replaced;
            else if (!decoded) resetLocked({update->sequence, update->base});
            else stageLocked(std::move(decoded), LiGetMicroseconds());
            continue;
        }
        m_Changed.wait_for(lock, std::chrono::microseconds(wake - now));
    }
}

}
