#pragma once

#include <cmath>

// Analytic damped spring. Sampling at the display's actual cadence also preserves velocity
// when the user reverses an animation before it has settled.
struct IslandSpring {
    double value = 0;
    double velocity = 0;
    bool initialized = false;

    void snap(double target)
    {
        value = target;
        velocity = 0;
        initialized = true;
    }

    double advance(double target, double stiffness, double damping, double seconds, bool snapNow, bool& moving)
    {
        if (!initialized || snapNow) {
            snap(target);
            return value;
        }
        const double omega = std::sqrt(stiffness);
        const double decay = damping * omega;
        const double frequency = omega * std::sqrt(1 - damping * damping);
        const double offset = value - target;
        const double b = (velocity + decay * offset) / frequency;
        const double envelope = std::exp(-decay * seconds);
        const double cosine = std::cos(frequency * seconds), sine = std::sin(frequency * seconds);
        value = target + envelope * (offset * cosine + b * sine);
        velocity = envelope * ((b * frequency - decay * offset) * cosine - (offset * frequency + decay * b) * sine);
        if (std::abs(value - target) < .002 && std::abs(velocity) < .02)
            snap(target);
        else
            moving = true;
        return value;
    }
};
