#include "devicevibration.h"

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Haptics.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace {
using namespace winrt::Windows::Devices::Haptics;
using namespace std::chrono;
using Clock = steady_clock;

class DeviceMotor {
public:
    DeviceMotor() : worker([this] { run(); }) {}
    ~DeviceMotor() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_all();
        worker.join();
    }

    bool available(bool wait) {
        std::unique_lock<std::mutex> lock(mutex);
        if (wait) wake.wait(lock, [this] { return ready; });
        return supported;
    }

    void play(int value, unsigned ms) {
        std::lock_guard<std::mutex> lock(mutex);
        if (!supported) return;
        level = std::clamp(value, 0, 255);
        deadline = Clock::now() + milliseconds(std::min(ms, 60000u));
        ++revision;
        wake.notify_all();
    }

private:
    void publish(bool found) {
        std::lock_guard<std::mutex> lock(mutex);
        ready = true;
        supported = found;
        wake.notify_all();
    }

    void process(const SimpleHapticsController& motor, const SimpleHapticsControllerFeedback& waveform) {
        const bool variable = motor.IsIntensitySupported();
        publish(true);
        unsigned seen = 0;
        bool playing = false;
        std::unique_lock<std::mutex> lock(mutex);
        while (!stopping) {
            int value = Clock::now() < deadline ? level : 0;
            bool changed = revision != seen;
            seen = revision;
            auto next = value ? deadline : Clock::time_point::max();
            bool on = value > 0;
            if (on && !variable && value < 255) {
                // Match the reference client's 20 ms duty cycle on binary motors.
                auto remaining = duration_cast<milliseconds>(deadline - Clock::now()).count();
                auto phase = (20 - std::max<int64_t>(0, remaining) % 20) % 20;
                int onMs = std::clamp(value * 20 / 255, 1, 19);
                on = phase < onMs;
                next = std::min(next, Clock::now() + milliseconds((on ? onMs : 20) - phase));
            }
            if (on != playing || (on && changed && variable)) {
                lock.unlock();
                if (!on) motor.StopFeedback();
                else if (variable) motor.SendHapticFeedback(waveform, value / 255.);
                else motor.SendHapticFeedback(waveform);
                lock.lock();
                playing = on;
            }
            auto updated = [this,seen] { return stopping || revision != seen; };
            if (next == Clock::time_point::max()) wake.wait(lock, updated);
            else wake.wait_until(lock, next, updated);
        }
        lock.unlock();
        if (playing) motor.StopFeedback();
    }

    void discover() {
        auto pending = VibrationDevice::GetDefaultAsync();
        if (pending.wait_for(seconds(2)) != winrt::Windows::Foundation::AsyncStatus::Completed) {
            pending.Cancel();
            publish(false);
            return;
        }
        auto device = pending.GetResults();
        auto motor = device ? device.SimpleHapticsController() : nullptr;
        SimpleHapticsControllerFeedback waveform{nullptr};
        if (motor) {
            for (auto const& feedback : motor.SupportedFeedback()) {
                if (feedback.Waveform() == KnownSimpleHapticsControllerWaveforms::RumbleContinuous()) {
                    waveform = feedback;
                    break;
                }
                if (feedback.Waveform() == KnownSimpleHapticsControllerWaveforms::BuzzContinuous()) waveform = feedback;
            }
        }
        if (waveform) process(motor, waveform);
        else publish(false);
    }

    void run() {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            struct ApartmentLifetime { ~ApartmentLifetime() { winrt::uninit_apartment(); } } apartment;
            discover();
        } catch (const winrt::hresult_error&) {
            // Older Windows builds, denied access and detached devices all
            // leave physical gamepad output available through SDL.
            publish(false);
        }
    }

    std::mutex mutex;
    std::condition_variable wake;
    bool ready = false, supported = false, stopping = false;
    unsigned revision = 0;
    int level = 0;
    Clock::time_point deadline{};
    std::thread worker;
};

DeviceMotor& deviceMotor() {
    static DeviceMotor instance;
    return instance;
}
}

bool DeviceVibration::probe() { return deviceMotor().available(true); }
bool DeviceVibration::available() { return deviceMotor().available(false); }
void DeviceVibration::play(int amplitude, unsigned durationMs) { deviceMotor().play(amplitude, durationMs); }
