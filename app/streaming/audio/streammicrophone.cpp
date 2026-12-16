#include "streammicrophone.h"
#include "imablock.h"
#include "../../../moonlight-common-c/sunbeam/extensions.h"

void StreamMicrophone::start()
{
    if (enabled() || !MoonbeamCanUseMicrophone()) return;
    m_RequestedAt = SDL_GetTicks();
    m_Sent = false;
    m_Failed = false;
    m_State = MoonbeamConfigureMicrophone(true) ? State::Connecting : State::Timeout;
}

void StreamMicrophone::stop()
{
    const bool notify = enabled();
    m_Stop = true;
    if (m_Sender) {
        SDL_WaitThread(m_Sender, nullptr);
        m_Sender = nullptr;
    }
    if (m_Device) {
        SDL_CloseAudioDevice(m_Device);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        m_Device = 0;
    }
    m_State = State::Off;
    if (notify) MoonbeamConfigureMicrophone(false);
}

void StreamMicrophone::fail(State error)
{
    stop();
    m_State = error;
}

void StreamMicrophone::poll()
{
    if (!enabled()) return;
    const auto status = MoonbeamMicrophoneStatus();
    if (status == 2) return fail(State::NoCable);
    if (m_Failed) return fail(State::DeviceError);
    if (m_Sent) {
        m_State = State::Recording;
        return;
    }
    if (SDL_GetTicks() - m_RequestedAt >= 4000) return fail(State::Timeout);
    // Do not open a recording device until the host confirms its output route.
    if (status == 1 && !m_Device && !open()) fail(State::DeviceError);
}

bool StreamMicrophone::open()
{
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return false;
    SDL_AudioSpec want{}, have{};
    want.freq = 16000;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 256;
    // Playback may request a raw WASAPI stream. Use processed voice input.
    const bool raw = SDL_GetHintBoolean("SDL_AUDIO_DEVICE_RAW_STREAM", SDL_FALSE);
    if (raw) SDL_SetHint("SDL_AUDIO_DEVICE_RAW_STREAM", "0");
    m_Device = SDL_OpenAudioDevice(nullptr, SDL_TRUE, &want, &have, 0);
    if (raw) SDL_SetHint("SDL_AUDIO_DEVICE_RAW_STREAM", "1");
    if (!m_Device) {
        SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "Microphone open failed: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    m_Stop = false;
    SDL_PauseAudioDevice(m_Device, 0);
    m_Sender = SDL_CreateThread(sendLoop, "StreamMic", this);
    return m_Sender != nullptr;
}

int SDLCALL StreamMicrophone::sendLoop(void* context)
{
    auto& mic = *static_cast<StreamMicrophone*>(context);
    ImaBlock encoder;
    ImaBlock::Samples samples{};
    uint32_t sequence = 0;
    Uint32 lastAudio = SDL_GetTicks();
    while (!mic.m_Stop) {
        if (SDL_GetAudioDeviceStatus(mic.m_Device) == SDL_AUDIO_STOPPED ||
            SDL_GetTicks() - lastAudio > 2000) break;
        const Uint32 bytes = SDL_GetQueuedAudioSize(mic.m_Device);
        if (bytes < sizeof(samples)) {
            SDL_Delay(4);
            continue;
        }
        // Drop stale audio after a blocked send instead of replaying a backlog.
        if (bytes > 4 * sizeof(samples)) {
            SDL_ClearQueuedAudio(mic.m_Device);
            continue;
        }
        if (SDL_DequeueAudio(mic.m_Device, samples.data(), sizeof(samples)) != sizeof(samples)) break;
        const auto packet = encoder.encode(samples, sequence++);
        if (mic.m_Stop || !MoonbeamSendMicrophone(packet.data())) break;
        lastAudio = SDL_GetTicks();
        mic.m_Sent = true;
    }
    if (!mic.m_Stop) mic.m_Failed = true;
    return 0;
}
