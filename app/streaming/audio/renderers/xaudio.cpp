#include "xaudio.h"
#include <ks.h>
#include <ksmedia.h>
#include <mmreg.h>

bool XAudioRenderer::prepareForPlayback(const OPUS_MULTISTREAM_CONFIGURATION* config)
{
    if (config->sampleRate < 1000 || config->samplesPerFrame <= 0) return false;

    WAVEFORMATEXTENSIBLE format{};
    switch (config->channelCount) {
    case 2: format.dwChannelMask = KSAUDIO_SPEAKER_STEREO; break;
    case 6: format.dwChannelMask = KSAUDIO_SPEAKER_5POINT1; break;
    case 8: format.dwChannelMask = KSAUDIO_SPEAKER_7POINT1_SURROUND; break;
    default: return false;
    }
    format.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    format.Format.nChannels = config->channelCount;
    format.Format.nSamplesPerSec = config->sampleRate;
    format.Format.wBitsPerSample = sizeof(float) * 8;
    format.Format.nBlockAlign = config->channelCount * sizeof(float);
    format.Format.nAvgBytesPerSec = config->sampleRate * format.Format.nBlockAlign;
    format.Format.cbSize = sizeof(format) - sizeof(format.Format);
    format.Samples.wValidBitsPerSample = format.Format.wBitsPerSample;
    format.SubFormat = GUID{STATIC_KSDATAFORMAT_SUBTYPE_IEEE_FLOAT};

    m_Library = LoadLibraryExW(L"xaudio2_9.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m_Library) m_Library = LoadLibraryExW(L"xaudio2_8.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m_Library) return false;
    using CreateEngine = HRESULT (WINAPI*)(IXAudio2**, UINT32, XAUDIO2_PROCESSOR);
    auto create = reinterpret_cast<CreateEngine>(GetProcAddress(m_Library, "XAudio2Create"));
    if (!create || FAILED(create(&m_Engine, 0, XAUDIO2_DEFAULT_PROCESSOR))) return false;
    if (FAILED(m_Engine->RegisterForCallbacks(this))) return false;
    m_Registered = true;

    // Keep the default virtual audio client so Windows can follow endpoint changes.
    if (FAILED(m_Engine->CreateMasteringVoice(&m_Master, XAUDIO2_DEFAULT_CHANNELS,
            XAUDIO2_DEFAULT_SAMPLERATE, 0, nullptr, nullptr, AudioCategory_GameMedia))) return false;
    if (FAILED(m_Engine->CreateSourceVoice(&m_Source, &format.Format))) return false;

    // Source buffers must remain valid until the engine has consumed them.
    m_Slots = qBound(2, config->sampleRate / (20 * config->samplesPerFrame), int(XAUDIO2_MAX_QUEUED_BUFFERS));
    m_SamplesPerSlot = config->samplesPerFrame * config->channelCount;
    // Reserve one extra slot so a device failure can still reach submitAudio for recovery.
    m_Samples.resize((m_Slots + 1) * m_SamplesPerSlot);
    if (FAILED(m_Source->Start())) return false;
    return true;
}

XAudioRenderer::~XAudioRenderer()
{
    if (m_Source) m_Source->DestroyVoice();
    if (m_Master) m_Master->DestroyVoice();
    if (m_Registered) m_Engine->UnregisterForCallbacks(this);
    if (m_Engine) m_Engine->Release();
    if (m_Library) FreeLibrary(m_Library);
}

void* XAudioRenderer::getAudioBuffer(int*)
{
    XAUDIO2_VOICE_STATE state{};
    m_Source->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    if (state.BuffersQueued >= m_Slots && !m_Failed.load()) return nullptr;
    return m_Samples.data() + m_NextSlot * m_SamplesPerSlot;
}

bool XAudioRenderer::submitAudio(int bytesWritten)
{
    if (m_Failed.load()) return false;
    if (bytesWritten == 0 || LiGetPendingAudioDuration() > 30) return true;
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = bytesWritten;
    buffer.pAudioData = reinterpret_cast<const BYTE*>(m_Samples.data() + m_NextSlot * m_SamplesPerSlot);
    if (FAILED(m_Source->SubmitSourceBuffer(&buffer))) return false;
    m_NextSlot = (m_NextSlot + 1) % (m_Slots + 1);
    return true;
}
