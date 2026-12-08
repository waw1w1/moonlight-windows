#pragma once
#include <algorithm>
#include <cstdint>

namespace DeviceVibration {
// GameStream sends two unsigned amplitudes. Android weights the low motor
// more heavily when it combines them on a device with one actuator.
inline int amplitude(uint16_t low, uint16_t high, int strength) {
    auto scale = [strength](uint16_t motor) {
        return (std::min)(65535, int(motor) * std::clamp(strength, 0, 200) / 100) >> 8;
    };
    return (std::min)(255, (80 * scale(low) + 33 * scale(high)) / 100);
}

bool probe(); // Waits for device discovery; call on the system-properties worker.
bool available();
void play(int amplitude, unsigned durationMs);
}
