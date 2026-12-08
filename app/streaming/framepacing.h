#pragma once

namespace FramePacing {
enum Mode { MinimumLatency, Balanced, CapFps, MaximumSmoothness };

struct Plan {
    Mode mode;
    int videoFps;
    bool preserveQueue() const { return mode == CapFps || mode == MaximumSmoothness; }
};

// Match Android's cap policy. Keep the desktop refresh rate on the launch
// request; the RTSP video target alone is one frame below the panel rate.
constexpr Plan forDisplay(Mode mode, int requested, int displayHz)
{
    if (mode != CapFps || requested < displayHz)
        return {mode, requested};
    if (displayHz <= 49 || requested > displayHz + 3)
        return {Balanced, requested};
    return {CapFps, displayHz - 1};
}
}
