#include "packets.h"
#include "streaming/video/localreceiver.h"
#include <chrono>
#include <cstdio>

using namespace fixture;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

static std::mutex lock;
static std::condition_variable event;
static bool supported;
static unsigned wakes;
static std::vector<std::array<uint32_t, 5>> messages;
static std::array<uint32_t, 16> report{};

extern "C" uint64_t LiGetMicroseconds()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count();
}

bool MoonbeamCanUpdate() { return supported; }
void MoonbeamSendUpdateStatus(uint32_t type, uint32_t seq, uint32_t frame, uint32_t width, uint32_t height)
{
    std::lock_guard<std::mutex> guard(lock);
    messages.push_back({type, seq, frame, width, height});
    event.notify_all();
}

void MoonbeamSendUpdateStats(const uint32_t* fields)
{
    std::lock_guard<std::mutex> guard(lock);
    std::copy_n(fields, report.size(), report.begin());
    event.notify_all();
}

static void wake()
{
    std::lock_guard<std::mutex> guard(lock);
    ++wakes;
    event.notify_all();
}

template<typename F> static void waitUntil(F condition)
{
    std::unique_lock<std::mutex> guard(lock);
    assert(event.wait_for(guard, 2500ms, condition));
}

static void waitForStatus(uint32_t type, uint32_t seq, uint32_t frame, unsigned count = 1,
                          unsigned width = 96, unsigned height = 54)
{
    waitUntil([&] {
        const std::array<uint32_t, 5> target{type, seq, frame, width, height};
        return std::count(messages.begin(), messages.end(), target) >= count;
    });
}

static void noAck(uint32_t seq)
{
    std::lock_guard<std::mutex> guard(lock);
    for (const auto& m : messages) assert(m[0] != MB_APPLIED || m[1] != seq);
}

int main()
{
    MoonbeamFeatures features{};
    features.localVersion = 4;
    features.patternVersion = 3;
    features.statsVersion = 2;
    Receiver receiver;
    receiver.configure(features);
    auto deliver = [&](const Bytes& bytes) {
        features.receiveUpdate(features.context, bytes.data(), int(bytes.size()));
    };
    assert(!receiver.start(96, 54, wake));
    supported = true;
    assert(receiver.start(96, 54, wake));
    deliver(packet(Sdr, 1, 2, solid()));
    assert(receiver.rate() < 0);
    receiver.videoPresented(2, LiGetMicroseconds() - 1200, Color::Sdr);
    waitForStatus(MB_READY, 0, 2);
    assert(receiver.rate() == 0 && !receiver.acquire(2));

    auto sendPart = [&](unsigned index) {
        deliver(packet(Sdr, 2, 2, pattern(), 1, 0, 0, index, 2));
    };
    sendPart(0);
    waitForStatus(MB_MISSING, 2, 2, 1, 2, 0);
    sendPart(1);
    waitUntil([] { return wakes == 1; });
    assert(!receiver.acquire(1));
    auto first = receiver.acquire(2);
    assert(first && first->sequence == 2);
    noAck(2);
    receiver.hostColorChanged(false);
    receiver.presented(first, true);
    waitForStatus(MB_APPLIED, 2, 2);
    auto late = packet(Sdr, 2, 2, solid());
    late.resize(12);
    deliver(late);
    assert(receiver.acquire(2) == first);
    sendPart(0);
    sendPart(1);
    waitForStatus(MB_APPLIED, 2, 2, 2); // Host retry, no redraw.
    deliver(packet(Sdr, 3, 2, solid(), 1, 2, 2));
    waitUntil([] { return wakes == 2; });
    auto foreground = receiver.acquire(2);
    assert(foreground && foreground->background == first->image);
    // The render thread already owns 3 when another snapshot is staged.
    deliver(packet(Sdr, 4, 2, {}, 0));
    waitUntil([] { return wakes == 3; });
    receiver.presented(foreground, true);
    waitForStatus(MB_APPLIED, 3, 2);
    auto clear = receiver.acquire(2);
    assert(clear && !clear->visible() && clear->sequence == 4);
    receiver.presented(clear, true);
    waitForStatus(MB_APPLIED, 4, 2);

    deliver(packet(Sdr, 5, 3, solid()));
    std::this_thread::sleep_for(20ms);
    assert(receiver.acquire(2) == clear && !receiver.acquire(3));
    receiver.videoPresented(3, LiGetMicroseconds() - 2000, Color::Sdr);
    waitUntil([] { return wakes == 4; });
    auto future = receiver.acquire(3);
    assert(future && future->sequence == 5);
    receiver.presented(future, true);
    waitForStatus(MB_APPLIED, 5, 3);
    waitUntil([] { return report[1] > 0; });
    {
        std::lock_guard<std::mutex> guard(lock);
        assert(report[0] == 2 && report[3] == 5 && report[4] == 4 && report[5] == 4);
        assert(report[6] <= report[10] && report[7] <= report[11] && report[12] == 2 && report[15] == 0);
    }
    assert(receiver.rate() > 0);
    receiver.submitted(4);
    waitForStatus(MB_RESET, 5, 3); // Missing output must not leave a stuck overlay.
    assert(!receiver.acquire(3));
    receiver.videoPresented(4, 0, Color::Hdr);
    waitForStatus(MB_READY, 1, 4);
    deliver(packet(Sdr, 6, 4, solid())); // Late SDR packet.
    deliver(packet(Hdr, 7, 4, solid(true)));
    waitUntil([] { return wakes >= 6; });
    auto pq = receiver.acquire(4);
    assert(pq && pq->sequence == 7 && pq->hdr);
    receiver.presented(pq, false);
    waitForStatus(MB_RESET, 7, 4);
    noAck(7);
    receiver.videoPresented(5, 0, Color::Sdr);
    deliver(packet(Sdr, 8, 5, solid(), 1, 7, 2));
    waitForStatus(MB_RESET, 8, 5); // Failed presentation never becomes a reference.
    receiver.videoPresented(6, 0, Color::Sdr);
    deliver(packet(Sdr, 9, 7, solid()));
    waitForStatus(MB_RESET, 9, 7); // Future base never arrived.
    receiver.videoPresented(8, 0, Color::Sdr);
    deliver(packet(Sdr, 10, 8, solid()));
    waitForStatus(MB_RESET, 10, 8); // Render never confirmed.
    noAck(10);
    receiver.stop();
    assert(receiver.start(96, 54, wake));
    receiver.videoPresented(10, 0, Color::Sdr);
    waitForStatus(MB_READY, 0, 10);
    auto corrupt = packet(Sdr, 11, 10, solid());
    corrupt.resize(12);
    deliver(corrupt);
    waitForStatus(MB_RESET, 11, 10);
    receiver.videoPresented(11, 0, Color::Sdr);
    waitForStatus(MB_READY, 0, 11);
    receiver.hostColorChanged(true);
    waitForStatus(MB_RESET, 0, 11);
    receiver.videoPresented(12, 0, Color::Hdr);
    waitForStatus(MB_READY, 1, 12);
    receiver.stop();
    waitForStatus(MB_RESET, 0, 12);
    deliver(packet(Sdr, 12, 11, solid()));
    assert(receiver.rate() < 0 && !receiver.acquire(11));
    std::puts("Receiver OK: receipts, idle rate, retries, lost base, timeouts, reset and restart");
}
