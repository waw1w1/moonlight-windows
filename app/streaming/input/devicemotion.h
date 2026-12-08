#pragma once

#include <array>
#include <cstdint>
#include <memory>

class DeviceMotion {
public:
    DeviceMotion();
    ~DeviceMotion();
    static unsigned probe();
    unsigned capabilities() const;
    void setRate(uint8_t type, unsigned hz);
    void suspend(bool suspended);
    void setRotation(unsigned quarterTurns);

    // Windows reports acceleration in g along the gravity vector and gyro in degrees/s.
    static std::array<float, 3> controllerAxes(bool gyro, unsigned rotation, float x, float y, float z);

private:
    struct Reader;
    std::unique_ptr<Reader> reader;
};
