#pragma once

#include "SDL_compat.h"

#include <atomic>

// All state transitions and device lifetime belong to the SDL event thread.
// Only the sender consumes the capture queue. It is joined before disconnect.
class StreamMicrophone
{
public:
    enum class State { Off, Connecting, Recording, Timeout, NoCable, DeviceError };

    void start();
    void stop();
    void poll();
    bool enabled() const { return m_State == State::Connecting || m_State == State::Recording; }
    State state() const { return m_State; }

private:
    void fail(State error);
    bool open();
    static int SDLCALL sendLoop(void* context);

    State m_State = State::Off;
    SDL_AudioDeviceID m_Device = 0;
    SDL_Thread* m_Sender = nullptr;
    Uint32 m_RequestedAt = 0;
    std::atomic_bool m_Stop{false}, m_Sent{false}, m_Failed{false};
};
