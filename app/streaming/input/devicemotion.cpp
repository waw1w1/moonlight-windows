#define NOMINMAX
#include "devicemotion.h"

#include <Limelight.h>
#include <roapi.h>
#include <winrt/Windows.Devices.Sensors.h>
#include <winrt/Windows.Foundation.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace {
using namespace winrt::Windows::Devices::Sensors;
using Clock = std::chrono::steady_clock;

struct Apartment {
    HRESULT result = RoInitialize(RO_INIT_MULTITHREADED);
    ~Apartment() { if (SUCCEEDED(result)) RoUninitialize(); }
};

template<typename Sensor, typename Factory>
Sensor defaultSensor() {
    // A settings probe may release the last COM apartment before streaming starts.
    // Acquire the factory in this apartment rather than reusing a cached COM pointer.
    auto factory = winrt::try_get_activation_factory<Sensor, Factory>();
    try { return factory ? factory.GetDefault() : nullptr; }
    catch (const winrt::hresult_error&) { return nullptr; }
}

template<typename Sensor>
void setInterval(const Sensor& sensor, unsigned ms) {
    try {
        if (sensor) sensor.ReportInterval(ms ? (std::max)(sensor.MinimumReportInterval(), ms) : 0);
    } catch (const winrt::hresult_error&) {}
}
}

std::array<float, 3> DeviceMotion::controllerAxes(bool gyro, unsigned rotation, float x, float y, float z)
{
    const float scale = gyro ? 1.f : -9.80665f;
    switch (rotation % 4) {
    case 1: return {-y * scale, z * scale, -x * scale};
    case 2: return {-x * scale, z * scale, y * scale};
    case 3: return {y * scale, z * scale, x * scale};
    default: return {x * scale, z * scale, -y * scale};
    }
}

unsigned DeviceMotion::probe()
{
    Apartment apartment;
    return (defaultSensor<Accelerometer, IAccelerometerStatics>() ? LI_CCAP_ACCEL : 0) |
           (defaultSensor<Gyrometer, IGyrometerStatics>() ? LI_CCAP_GYRO : 0);
}

struct DeviceMotion::Reader {
    struct Channel {
        unsigned period = 0;
        unsigned applied = 0;
        bool reported = false;
        std::array<float, 3> last{};
        Clock::time_point next{};
    };
    std::mutex mutex;
    std::condition_variable wake;
    Channel channels[2];
    unsigned caps = 0, rotation = 0;
    bool ready = false, paused = false, done = false;
    std::thread worker;

    Reader() : worker([this] { run(); }) {}
    ~Reader() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            done = true;
        }
        wake.notify_one();
        worker.join();
    }

    void run() {
        Apartment apartment;
        auto accel = defaultSensor<Accelerometer, IAccelerometerStatics>();
        auto gyro = defaultSensor<Gyrometer, IGyrometerStatics>();
        std::unique_lock<std::mutex> lock(mutex);
        caps = (accel ? LI_CCAP_ACCEL : 0) | (gyro ? LI_CCAP_GYRO : 0);
        ready = true;
        wake.notify_all();
        while (!done) {
            auto deadline = Clock::time_point::max();
            for (unsigned i = 0; i < 2; ++i) {
                auto& ch = channels[i];
                const unsigned interval = paused ? 0 : ch.period;
                if (interval != ch.applied) {
                    if (i) setInterval(gyro, interval);
                    else setInterval(accel, interval);
                    ch.applied = interval;
                    ch.reported = false;
                    ch.next = Clock::now();
                }
                if (!interval) continue;
                if (Clock::now() >= ch.next) {
                    ch.next = Clock::now() + std::chrono::milliseconds(interval);
                    deadline = (std::min)(deadline, ch.next);
                    try {
                        std::array<float, 3> data;
                        if (i) {
                            auto r = gyro.GetCurrentReading();
                            if (!r) continue;
                            data = controllerAxes(true, rotation, float(r.AngularVelocityX()), float(r.AngularVelocityY()), float(r.AngularVelocityZ()));
                        } else {
                            auto r = accel.GetCurrentReading();
                            if (!r) continue;
                            data = controllerAxes(false, rotation, float(r.AccelerationX()), float(r.AccelerationY()), float(r.AccelerationZ()));
                        }
                        if (!ch.reported || ch.last != data) {
                            LiSendControllerMotionEvent(0, i ? LI_MOTION_TYPE_GYRO : LI_MOTION_TYPE_ACCEL, data[0], data[1], data[2]);
                            ch.last = data;
                            ch.reported = true;
                        }
                    } catch (const winrt::hresult_error&) {}
                }
                deadline = (std::min)(deadline, ch.next);
            }
            if (deadline == Clock::time_point::max()) wake.wait(lock);
            else wake.wait_until(lock, deadline);
        }
        if (channels[0].applied) setInterval(accel, 0);
        if (channels[1].applied) setInterval(gyro, 0);
    }
};

DeviceMotion::DeviceMotion() : reader(std::make_unique<Reader>()) {}
DeviceMotion::~DeviceMotion() = default;

unsigned DeviceMotion::capabilities() const {
    std::unique_lock<std::mutex> lock(reader->mutex);
    reader->wake.wait(lock, [this] { return reader->ready; });
    return reader->caps;
}

void DeviceMotion::setRate(uint8_t type, unsigned hz) {
    if (type != LI_MOTION_TYPE_ACCEL && type != LI_MOTION_TYPE_GYRO) return;
    std::lock_guard<std::mutex> lock(reader->mutex);
    const bool gyro = type == LI_MOTION_TYPE_GYRO;
    auto& ch = reader->channels[gyro ? 1 : 0];
    hz = (std::min)(hz, 200u);
    ch.period = hz && (reader->caps & (gyro ? LI_CCAP_GYRO : LI_CCAP_ACCEL)) ? (1000 + hz - 1) / hz : 0;
    reader->wake.notify_one();
}

void DeviceMotion::suspend(bool suspended) {
    std::lock_guard<std::mutex> lock(reader->mutex);
    if (reader->paused == suspended) return;
    reader->paused = suspended;
    if (suspended && reader->channels[1].period)
        LiSendControllerMotionEvent(0, LI_MOTION_TYPE_GYRO, 0, 0, 0);
    reader->wake.notify_one();
}

void DeviceMotion::setRotation(unsigned rotation) {
    std::lock_guard<std::mutex> lock(reader->mutex);
    reader->rotation = rotation;
}
