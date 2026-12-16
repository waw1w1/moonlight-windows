#include "streaming/audio/imablock.h"
#include "streaming/audio/streammicrophone.h"
#include "streaming/sunbeamfeatures.h"

#include <cassert>
#include <map>
#include <string>

// Capture uses the real SDL dummy device and production sender. Only the
// remote endpoint is simulated, including refusal and mid-stream failure.
static bool available, requested;
static std::atomic_bool accepting;
static std::atomic_uint32_t status, packets;

bool MoonbeamCanUseMicrophone() { return available; }
uint32_t MoonbeamMicrophoneStatus() { return status; }
bool MoonbeamConfigureMicrophone(bool enabled)
{
    status = 0;
    requested = enabled;
    return true;
}
bool MoonbeamSendMicrophone(const uint8_t* bytes)
{
    assert(requested);
    const uint32_t seq = uint32_t(bytes[0]) << 24 | uint32_t(bytes[1]) << 16 | bytes[2] << 8 | bytes[3];
    assert(seq == packets);
    for (int i = 4; i < 168; ++i) assert(bytes[i] == 0);
    ++packets;
    return accepting;
}

static void waitFor(StreamMicrophone& mic, StreamMicrophone::State expected)
{
    const auto start = SDL_GetTicks();
    while (mic.state() != expected && SDL_GetTicks() - start < 1500) {
        mic.poll();
        SDL_Delay(2);
    }
    assert(mic.state() == expected);
}

int main()
{
    std::map<std::string, std::string> info;
    const auto negotiate = [&](bool nvidia = false) {
        return sunbeamFeatures(nvidia, [&](const char* key) { return info[key]; });
    };
    assert(!negotiate().localVersion && !negotiate().assist);
    info["SunshineTelemetryVersion"] = info["SunshineNetworkFeedbackVersion"] = "1";
    info["SunshineVideoRepairVersion"] = info["SunshineStreamAssistVersion"] = "1";
    info["SunshineLocalUpdateStatsVersion"] = info["SunshineLocalUpdateTimingVersion"] = "1";
    info["SunshineHdrUpdateVersion"] = "1";
    auto f = negotiate();
    assert(f.telemetry && f.feedback && f.repair && f.assist && !f.localVersion && !f.statsVersion);
    info["SunshineLocalUpdateVersion"] = "1";
    assert(negotiate().localVersion == 1 && negotiate().statsVersion == 1);
    info["SunshineAdaptiveUpdateVersion"] = "2";
    assert(negotiate().localVersion == 2 && negotiate().statsVersion == 1);
    for (int i = 1; i <= 3; ++i) {
        info["SunshinePatternUpdateVersion"] = std::to_string(i);
        f = negotiate();
        assert(f.localVersion == (i == 3 ? 4u : 3u) && f.patternVersion == unsigned(i) && f.statsVersion == 2);
    }
    info["SunshineHdrUpdateVersion"] = "0";
    assert(negotiate().localVersion == 3);
    info["SunshinePatternUpdateVersion"] = "4";
    assert(negotiate().localVersion == 2 && !negotiate().patternVersion);
    info["SunshineAdaptiveUpdateVersion"] = "02";
    assert(negotiate().localVersion == 1);
    f = negotiate(true);
    assert(!f.telemetry && !f.feedback && !f.repair && !f.assist && !f.localVersion);

    ImaBlock encoder;
    ImaBlock::Samples samples{};
    for (size_t i = 0; i < samples.size(); ++i) samples[i] = i % 2 ? 32767 : -32768;
    const auto packet = encoder.encode(samples, 0x01234567);
    assert(packet[0] == 1 && packet[1] == 0x23 && packet[2] == 0x45 && packet[3] == 0x67);
    assert(packet[4] == 0 && packet[5] == 128 && packet[6] == 0 && packet[7] == 0);
    assert(packet[8] == 0xa7 && packet.back() < 16);
    assert(encoder.encode(samples, 0)[6] == 88);

    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    assert(SDL_Init(SDL_INIT_TIMER) == 0);
    StreamMicrophone mic;
    using State = StreamMicrophone::State;
    mic.start();
    assert(!mic.enabled() && !requested);
    available = true;
    mic.start();
    mic.poll();
    assert(requested && !SDL_WasInit(SDL_INIT_AUDIO) && !packets);
    status = 2;
    mic.poll();
    assert(!requested && !mic.enabled() && mic.state() == State::NoCable);
    mic.start();
    mic.stop();
    status = 1;
    mic.poll();
    assert(!requested && !SDL_WasInit(SDL_INIT_AUDIO));
    assert(SDL_InitSubSystem(SDL_INIT_AUDIO) == 0); // Existing playback session.
    for (int i = 0; i < 2; ++i) {
        packets = 0;
        accepting = true;
        mic.start();
        status = 1;
        waitFor(mic, State::Recording);
        if (i) {
            accepting = false;
            waitFor(mic, State::DeviceError);
        } else mic.stop();
        const auto sent = packets.load();
        SDL_Delay(45);
        assert(sent && packets == sent && !requested && SDL_WasInit(SDL_INIT_AUDIO));
    }
    SDL_Quit();
}
