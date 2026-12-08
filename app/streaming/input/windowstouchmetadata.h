#pragma once

#include <SDL_events.h>
#include <windows.h>
#include <deque>

class WindowsTouchMetadata {
public:
    void recordPointer(HWND window, UINT message, UINT32 id);
    void recordTouch(HWND window, WPARAM count, LPARAM input);
    void clear() { samples.clear(); }
    bool take(const SDL_TouchFingerEvent& event, int videoWidth, int videoHeight,
              float& pressure, float& major, float& minor, uint16_t& orientation);
private:
    struct Sample {
        Uint32 ticks, type, id;
        float x, y, width, height, pressure;
        uint16_t rotation;
    };
    void record(HWND window, Uint32 type, Uint32 id, POINT center, int width, int height,
                float pressure, uint16_t rotation);
    std::deque<Sample> samples;
};
