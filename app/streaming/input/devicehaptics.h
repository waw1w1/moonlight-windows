#pragma once

namespace DeviceHaptics {
    enum Capability { Available = 1, Intensity = 2 };
    int capabilities();
    void setAmplitude(int amplitude);
}
