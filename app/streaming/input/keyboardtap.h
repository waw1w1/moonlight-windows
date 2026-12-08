#pragma once

#include <QSet>
#include <SDL_events.h>

class KeyboardTap {
public:
    enum Result { Forward, CancelRemoteTouch, Consume, ToggleKeyboard };

    Result update(const SDL_TouchFingerEvent& event) {
        if (event.type == SDL_FINGERDOWN) {
            contacts.insert(event.fingerId);
            if (!consuming && contacts.size() == 3) {
                consuming = eligible = true;
                started = event.timestamp;
                return CancelRemoteTouch;
            }
            if (contacts.size() > 3) eligible = false;
        }
        if (event.type == SDL_FINGERUP) contacts.remove(event.fingerId);
        if (!consuming) return Forward;
        if (!contacts.isEmpty()) return Consume;
        consuming = false;
        return eligible && event.timestamp - started < 300 ? ToggleKeyboard : Consume;
    }
    bool empty() const { return contacts.isEmpty(); }
private:
    QSet<SDL_FingerID> contacts;
    Uint32 started = 0;
    bool consuming = false, eligible = false;
};
