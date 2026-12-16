// Optional cross-repository test. Only GPU change detection and physical
// presentation are replaced. Sunbeam builds, budgets, fragments, retries
// and confirms the actual snapshots consumed by our receiver.
#include "packets.h"
#include "streaming/video/localreceiver.h"
#include "src/local_update_channel.h"
#include "src/platform/windows/adaptive_update.h"

#include <chrono>
#include <cstdio>
#include <random>

using namespace fixture;
using namespace std::chrono_literals;
using Host = stream::local_update_channel_t;
using Encoder = platf::dxgi::adaptive_update_encoder_t;
using Update = video::local_update_t;

static Host* host;
static uint32_t version;
static std::mutex mutex;
static std::condition_variable changed;
static uint32_t ready, applied, missing, resets, draws, samples;

extern "C" uint64_t LiGetMicroseconds()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(Host::clock::now().time_since_epoch()).count();
}

bool MoonbeamCanUpdate() { return true; }

static std::string_view payload(const Bytes& bytes)
{
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

void MoonbeamSendUpdateStatus(uint32_t type, uint32_t seq, uint32_t frame, uint32_t width, uint32_t height)
{
    Bytes data;
    for (auto value : {version, type, seq, frame, width, height}) number(data, value);
    assert(host->accept(payload(data), Host::clock::now()));
    std::lock_guard guard(mutex);
    if (type == MB_MISSING) missing = width;
    if (type == MB_READY) ++ready;
    if (type == MB_APPLIED) applied = seq;
    if (type == MB_RESET) ++resets;
    changed.notify_all();
}

void MoonbeamSendUpdateStats(const uint32_t* fields)
{
    Bytes data;
    for (int i = 0; i < 16; ++i) number(data, fields[i]);
    const auto stats = stream::renderer_sample_t::decode(payload(data), {});
    assert(stats && stats->timed == (version >= 3));
    assert(stats->drawn == 3 && stats->committed == 3 && stats->video_count == 1);
    assert(!stream::renderer_sample_t::decode(payload(data), stats->sequence));
    std::lock_guard guard(mutex);
    ++samples;
    changed.notify_all();
}

template<typename F> static void waitUntil(F condition)
{
    std::unique_lock guard(mutex);
    assert(changed.wait_for(guard, 2500ms, condition));
}

static void session(unsigned protocol, bool hdr)
{
    constexpr unsigned width = 256, height = 128, base = 31;
    Host channel(width, height, 720, 35000, 60);
    channel.set_hdr(hdr);
    host = &channel;
    version = protocol;
    ready = applied = missing = resets = draws = samples = 0;
    MoonbeamFeatures features{};
    features.localVersion = version;
    features.patternVersion = version >= 3 ? 3 : 0;
    features.statsVersion = version >= 3 ? 2 : 1;
    Receiver receiver;
    receiver.configure(features);
    assert(receiver.start(width, height, [] {
        std::lock_guard guard(mutex);
        ++draws;
        changed.notify_all();
    }));
    receiver.videoPresented(base, LiGetMicroseconds() - 600, hdr ? Color::Hdr : Color::Sdr);
    waitUntil([] { return ready == 1; });

    Encoder encoder;
    // Emulate a single 16x16 GPU tile, including the dense grid and atlas.
    std::vector<uint32_t> gpu(Encoder::words(width, height));
    gpu[0] = gpu[1] = 1;
    gpu[2] = 256;
    gpu[3] = 1 | (256 << 1);
    gpu[261] = 0xff00;
    gpu[262] = 1;
    const unsigned pixels = 261 + 2 * (width / 16) * (height / 16);
    std::mt19937 generator(635);
    for (unsigned i = 0; i < 256; ++i) gpu[pixels+i] = generator() | (hdr ? 0xc0000000 : 0xff000000);

    for (unsigned step = 1; step <= 3; ++step) {
        // The second snapshot uses the committed reference. The third costs
        // enough to fragment again and will be protected by actual host XOR.
        if (step == 2) gpu[pixels + 32] ^= 1;
        if (step == 3) {
            for (unsigned i = 0; i < 256; ++i)
                gpu[pixels+i] = generator() | (hdr ? 0xc0000000 : 0xff000000);
        }
        Update update;
        update.mode = channel.prepare(Host::clock::now(), &update);
        assert(update.mode == (step == 1 ? Update::mode_e::start : Update::mode_e::extend));
        assert(update.reference == step - 1);
        assert(encoder.encode(update, width, height, gpu));
        if (step == 2) assert(boost::endian::load_big_u32(update.data.data() + 20) == 1);
        assert(channel.submit(Host::clock::now(), base, video::change_e::local, update, false) == Host::decision_e::patch);
        unsigned delivered = 0;
        auto deliver = [&](std::string_view msg) {
            features.receiveUpdate(features.context, reinterpret_cast<const uint8_t*>(msg.data()), int(msg.size()));
            return true;
        };
        assert(channel.service(Host::clock::now(), 8, [&](std::string_view msg) {
            ++delivered;
            if (step != 2 && delivered == 1) return true; // Deliberately drop fragment zero.
            return deliver(msg);
        }));
        if (step == 1) {
            assert(delivered == 2);
            waitUntil([] { return missing == 1; });
            unsigned repairs = 0;
            assert(channel.service(Host::clock::now(), 8, [&](std::string_view msg) {
                ++repairs;
                return deliver(msg);
            }));
            assert(repairs == 1);
        }
        if (step == 3) assert(delivered == 3);
        waitUntil([&] { return draws == step; });
        auto picture = receiver.acquire(base);
        assert(picture && picture->sequence == step && picture->hdr == hdr);
        const auto& region = picture->image->regions.at(0);
        for (unsigned i = 0; i < 256; ++i) assert(region.at(i % 16, i / 16) == gpu[pixels + i]);
        receiver.presented(picture, true);
        waitUntil([&] { return applied == step; });
    }
    waitUntil([] { return samples == 1; });
    const auto total = channel.counters();
    assert(total.applied == 3 && total.repairs == 1 && total.parity >= 1 && total.referenced >= 1);
    receiver.stop();
    assert(resets == 1);
    assert(channel.submit(Host::clock::now(), base, video::change_e::unchanged, {}, false) == Host::decision_e::restore);
    std::printf("Sunbeam v%u %s OK: selective repair, confirmed reference, parity, stats, video restore\n",
                protocol, hdr ? "HDR" : "SDR");
}

int main()
{
    session(2, false);
    session(3, false);
    session(4, false);
    session(4, true);
}
