#pragma once

#include "renderer.h"
#include <windows.h>
#include <xaudio2.h>
#include <atomic>
#include <vector>

// A shared Windows game-media session allows endpoint effects to process the stream.
class XAudioRenderer final : public IAudioRenderer, private IXAudio2EngineCallback
{
public:
    ~XAudioRenderer() override;
    bool prepareForPlayback(const OPUS_MULTISTREAM_CONFIGURATION* config) override;
    void* getAudioBuffer(int* size) override;
    bool submitAudio(int bytesWritten) override;
    AudioFormat getAudioBufferFormat() override { return AudioFormat::Float32NE; }

private:
    void STDMETHODCALLTYPE OnProcessingPassStart() override {}
    void STDMETHODCALLTYPE OnProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnCriticalError(HRESULT) override { m_Failed.store(true); }

    HMODULE m_Library = nullptr;
    IXAudio2* m_Engine = nullptr;
    IXAudio2MasteringVoice* m_Master = nullptr;
    IXAudio2SourceVoice* m_Source = nullptr;
    bool m_Registered = false;
    std::atomic_bool m_Failed{false};
    std::vector<float> m_Samples;
    unsigned m_Slots = 0;
    unsigned m_SamplesPerSlot = 0;
    unsigned m_NextSlot = 0;
};
