#include "devicehaptics.h"

#ifdef _WIN32
#include <winrt/windows.foundation.collections.h>
#include <winrt/windows.devices.haptics.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

using namespace std::chrono_literals;
using namespace winrt::Windows::Devices::Haptics;
using winrt::Windows::Foundation::AsyncStatus;

namespace {
class Vibrator
{
public:
    Vibrator() : worker([this] { run(); }) {}
    ~Vibrator()
    {
        {
            std::lock_guard lock(mutex);
            closing = true;
        }
        changed.notify_all();
        worker.join();
    }

    int capabilities()
    {
        std::unique_lock lock(mutex);
        changed.wait(lock, [this] { return ready; });
        return flags;
    }

    void setAmplitude(int value)
    {
        std::lock_guard lock(mutex);
        amplitude = value;
        ++revision;
        changed.notify_all();
    }

private:
    void run()
    {
        try {
            winrt::init_apartment();
            struct Apartment { ~Apartment() { winrt::uninit_apartment(); } } apartment;
            auto request = VibrationDevice::GetDefaultAsync();
            if (request.wait_for(2s) == AsyncStatus::Completed) {
                if (auto device = request.GetResults()) {
                    auto controller = device.SimpleHapticsController();
                    for (auto const& effect : controller.SupportedFeedback()) {
                        auto waveform = effect.Waveform();
                        if (waveform == KnownSimpleHapticsControllerWaveforms::RumbleContinuous() ||
                            waveform == KnownSimpleHapticsControllerWaveforms::BuzzContinuous()) {
                            play(controller, effect);
                            break;
                        }
                    }
                }
            } else request.Cancel();
        } catch (winrt::hresult_error const&) {
            // Windows may have no system vibration device, or it may be disconnected.
        }
        std::lock_guard lock(mutex);
        ready = true;
        flags = 0;
        changed.notify_all();
    }

    void play(SimpleHapticsController const& controller, SimpleHapticsControllerFeedback const& effect)
    {
        const bool intensity = controller.IsIntensitySupported();
        std::unique_lock lock(mutex);
        flags = DeviceHaptics::Available | (intensity ? DeviceHaptics::Intensity : 0);
        ready = true;
        changed.notify_all();
        unsigned applied = 0;
        while (!closing) {
            changed.wait(lock, [&] { return closing || revision != applied; });
            if (closing) break;
            applied = revision;
            const int value = amplitude;
            if (value == 0) {
                controller.StopFeedback();
                continue;
            }

            const auto expiry = std::chrono::steady_clock::now() + 60s;
            auto interrupted = [&] { return closing || applied != revision; };
            if (intensity || value == 255) {
                if (intensity) controller.SendHapticFeedback(effect, value / 255.0);
                else controller.SendHapticFeedback(effect);
                changed.wait_until(lock, expiry, interrupted);
            } else {
                // Binary actuators emulate intensity with Android's 20 ms duty cycle.
                auto on = std::chrono::milliseconds(20 * value / 255);
                while (on.count() && !interrupted() && std::chrono::steady_clock::now() < expiry) {
                    controller.SendHapticFeedback(effect);
                    changed.wait_for(lock, on, interrupted);
                    controller.StopFeedback();
                    changed.wait_for(lock, 20ms - on, interrupted);
                }
            }
            controller.StopFeedback();
        }
        controller.StopFeedback();
    }

    std::mutex mutex;
    std::condition_variable changed;
    bool ready = false, closing = false;
    int flags = 0, amplitude = 0;
    unsigned revision = 0;
    std::thread worker;
};

Vibrator& vibrator()
{
    static Vibrator instance;
    return instance;
}
}

int DeviceHaptics::capabilities() { return vibrator().capabilities(); }
void DeviceHaptics::setAmplitude(int amplitude) { vibrator().setAmplitude(amplitude); }
#else
int DeviceHaptics::capabilities() { return 0; }
void DeviceHaptics::setAmplitude(int) {}
#endif
