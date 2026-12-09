#pragma once

#include "settings/streamingpreferences.h"
#include "backend/computermanager.h"

#include "SDL_compat.h"
#include <QSet>

struct GamepadState {
    SDL_GameController* controller;
    SDL_JoystickID jsId;
    short index;

#if !SDL_VERSION_ATLEAST(2, 0, 9)
    SDL_Haptic* haptic;
    int hapticMethod;
    int hapticEffectId;
#endif

    SDL_TimerID mouseEmulationTimer;
    SDL_atomic_t scrollStick;
    uint32_t lastStartDownTime;

    bool clickpadButtonEmulationEnabled;
    bool emulatedClickpadButtonDown;

#if SDL_VERSION_ATLEAST(2, 0, 14)
    bool useDeviceSensors;
    bool emulateMotionClickpad;
    bool touchpadUnsupported;
    bool touchpadMousePressed;
    uint16_t gyroReportPeriodMs;
    float lastGyroEventData[SDL_arraysize(SDL_ControllerSensorEvent::data)];
    uint32_t lastGyroEventTime;

    uint16_t accelReportPeriodMs;
    float lastAccelEventData[SDL_arraysize(SDL_ControllerSensorEvent::data)];
    uint32_t lastAccelEventTime;
#endif

    int buttons;
    short rawLeftX, rawLeftY, rawRightX, rawRightY;
    short lsX, lsY;
    short rsX, rsY;
    unsigned char lt, rt;
};


struct DualSenseOutputReport{
    uint8_t validFlag0;
    uint8_t validFlag1;

    /* For DualShock 4 compatibility mode. */
    uint8_t motorRight;
    uint8_t motorLeft;

    /* Audio controls */
    uint8_t reserved[4];
    uint8_t muteButtonLed;

    uint8_t powerSaveControl;
    uint8_t rightTriggerEffectType;
    uint8_t rightTriggerEffect[DS_EFFECT_PAYLOAD_SIZE];
    uint8_t leftTriggerEffectType;
    uint8_t leftTriggerEffect[DS_EFFECT_PAYLOAD_SIZE];
    uint8_t reserved2[6];

    /* LEDs and lightbar */
    uint8_t validFlag2;
    uint8_t reserved3[2];
    uint8_t lightbarSetup;
    uint8_t ledBrightness;
    uint8_t playerLeds;
    uint8_t lightbarRed;
    uint8_t lightbarGreen;
    uint8_t lightbarBlue;
};

// activeGamepadMask is a short, so we're bounded by the number of mask bits
#define MAX_GAMEPADS 16

#define MAX_FINGERS 2

#define GAMEPAD_HAPTIC_METHOD_NONE 0
#define GAMEPAD_HAPTIC_METHOD_LEFTRIGHT 1
#define GAMEPAD_HAPTIC_METHOD_SIMPLERUMBLE 2

#define GAMEPAD_HAPTIC_SIMPLE_HIFREQ_MOTOR_WEIGHT 0.33
#define GAMEPAD_HAPTIC_SIMPLE_LOWFREQ_MOTOR_WEIGHT 0.8

class SdlInputHandler
{
public:
    explicit SdlInputHandler(StreamingPreferences& prefs, int streamWidth, int streamHeight);

    ~SdlInputHandler();

    void setWindow(SDL_Window* window);

    void handleKeyEvent(SDL_KeyboardEvent* event);

    void handleMouseButtonEvent(SDL_MouseButtonEvent* event);

    void handleMouseMotionEvent(SDL_MouseMotionEvent* event);

    void handleMouseWheelEvent(SDL_MouseWheelEvent* event);

    void handleControllerAxisEvent(SDL_ControllerAxisEvent* event);

    void handleControllerButtonEvent(SDL_ControllerButtonEvent* event);

    void handleControllerDeviceEvent(SDL_ControllerDeviceEvent* event);

#if SDL_VERSION_ATLEAST(2, 0, 14)
    void handleDeviceSensorEvent(const SDL_SensorEvent& event);
    void handleControllerSensorEvent(SDL_ControllerSensorEvent* event);

    void handleControllerTouchpadEvent(SDL_ControllerTouchpadEvent* event);
#endif

#if SDL_VERSION_ATLEAST(2, 24, 0)
    void handleJoystickBatteryEvent(SDL_JoyBatteryEvent* event);
#endif

    void handleJoystickArrivalEvent(SDL_JoyDeviceEvent* event);

    void sendText(QString& string);

    void rumble(uint16_t controllerNumber, uint16_t lowFreqMotor, uint16_t highFreqMotor);

    void rumbleTriggers(uint16_t controllerNumber, uint16_t leftTrigger, uint16_t rightTrigger);

    void setMotionEventState(uint16_t controllerNumber, uint8_t motionType, uint16_t reportRateHz);

    void setControllerLED(uint16_t controllerNumber, uint8_t r, uint8_t g, uint8_t b);

    void setAdaptiveTriggers(uint16_t controllerNumber, DualSenseOutputReport *report);

    void handleTouchFingerEvent(SDL_TouchFingerEvent* event);

    int getAttachedGamepadMask();

    void raiseAllKeys();
    bool absoluteMouseMode() const { return m_AbsoluteMouseMode; }
    void setAbsoluteMouseMode(bool enabled) { m_AbsoluteMouseMode = enabled; }
    void resetIslandGamepads();
    void setInputOptions(bool faces, bool mouse, bool reverseScroll) {
        m_SwapFaceButtons = faces;
        m_SwapMouseButtons = mouse;
        m_ReverseScrollDirection = reverseScroll;
    }
    void setMouseControls(bool gamepad, int scrollStick, bool sideButtons);
    void updateLocalVibration();
    void setScreenGamepad(SDL_JoystickID id, bool compact);
    void setRumbleStrength(int percent) { m_RumbleStrength = percent; }
    void setVolumeKeysToHost(bool enabled) { m_VolumeKeysToHost = enabled; }
    void setTrackpad(bool enabled);
    void cancelTouchInput();
    int processTouchTimers(int maximumWait);

    void notifyMouseLeave();

    void notifyFocusLost();

    void notifyFocusGained();

    bool isCaptureActive();

    bool isSystemKeyCaptureActive();

    void setCaptureActive(bool active);

    bool isMouseInVideoRegion(int mouseX, int mouseY, int windowWidth = -1, int windowHeight = -1);

    void updateKeyboardGrabState();
    void setSystemKeyCapture(StreamingPreferences::CaptureSysKeysMode mode) {
        raiseAllKeys();
        m_CaptureSystemKeysMode = mode;
        updateKeyboardGrabState();
    }

    void updatePointerRegionLock();

    static
    QString getUnmappedGamepads();

private:
    enum KeyCombo {
        KeyComboQuit,
        KeyComboUngrabInput,
        KeyComboToggleFullScreen,
        KeyComboToggleStatsOverlay,
        KeyComboToggleMouseMode,
        KeyComboToggleCursorHide,
        KeyComboToggleMinimize,
        KeyComboPasteText,
        KeyComboTogglePointerRegionLock,
        KeyComboQuitAndExit,
        KeyComboToggleKeyboardGrab,
        KeyComboMax
    };

    GamepadState*
    findStateForGamepad(SDL_JoystickID id);

    void sendGamepadState(GamepadState* state);

    void sendGamepadBatteryState(GamepadState* state, SDL_JoystickPowerLevel level);

    void handleAbsoluteFingerEvent(SDL_TouchFingerEvent* event);

    void emulateAbsoluteFingerEvent(SDL_TouchFingerEvent* event);

    void disableTouchFeedback();

    void handleRelativeFingerEvent(SDL_TouchFingerEvent* event);

    void performSpecialKeyCombo(KeyCombo combo);

    static
    Uint32 mouseEmulationTimerCallback(Uint32 interval, void* param);

    SDL_Window* m_Window = nullptr;
    StreamingPreferences& m_Preferences;
    enum class LocalVibration { None, ScreenGamepad, Fallback };
    LocalVibration m_LocalVibration = LocalVibration::None;
    SDL_JoystickID m_ScreenGamepad = -1;
    bool m_ScreenGamepadCompact = false;
    uint16_t m_LocalLowMotor = 0, m_LocalHighMotor = 0;
    bool m_MultiController;
#if SDL_VERSION_ATLEAST(2, 0, 14)
    bool m_DeviceSensorSubsystem = false;
    SDL_Sensor* m_DeviceAccel = nullptr;
    SDL_Sensor* m_DeviceGyro = nullptr;
    void closeDeviceSensors();
    int deviceRotation() const;
    int m_DeviceRotation = 0;
    bool m_HaveSensorRotation = false;
    Uint32 m_RotationCheckedAt = 0;
    void setTouchpadMousePressed(GamepadState* state, bool pressed);
    void cancelControllerTouches(GamepadState& state);
    QHash<SDL_JoystickID, QHash<int, QSet<int>>> m_ControllerTouches;
#endif
    bool m_GamepadTouchpadMouse;
    bool m_GamepadMotionSensors;
    bool m_GamepadMouse;
    int m_StickDeadzone;
    int m_ScrollStick;
    bool m_VolumeKeysToHost = false;
    bool m_SideButtons;
    bool m_SwapMouseButtons;
    bool m_ReverseScrollDirection;
    bool m_SwapFaceButtons;

    bool m_NeedsManualCaptureOnLeave;
    int m_RumbleStrength = qBound(0, QSettings().value("input/rumbleStrength", 100).toInt(), 100);
    bool m_MouseWasInVideoRegion;
    bool m_PendingMouseButtonsAllUpOnVideoRegionLeave;
    bool m_PointerRegionLockActive;
    bool m_PointerRegionLockToggledByUser;

    int m_GamepadMask;
    GamepadState m_GamepadState[MAX_GAMEPADS];
    QSet<uint32_t> m_KeysDown;
    bool m_FakeMouseCaptureActive;
    bool m_KeyboardCaptureActive;
    QString m_OldIgnoreDevices;
    QString m_OldIgnoreDevicesExcept;
    QStringList m_IgnoreDeviceGuids;
    StreamingPreferences::CaptureSysKeysMode m_CaptureSystemKeysMode;
    int m_MouseCursorCapturedVisibilityState;

    struct {
        KeyCombo keyCombo;
        SDL_Keycode keyCode;
        SDL_Scancode scanCode;
        bool enabled;
    } m_SpecialKeyCombos[KeyComboMax];

    SDL_TouchFingerEvent m_LastTouchDownEvent;
    SDL_TouchFingerEvent m_LastTouchUpEvent;
    uint64_t m_LongPressDeadline;
    int m_StreamWidth;
    int m_StreamHeight;
    bool m_AbsoluteMouseMode;
    bool m_AbsoluteTouchMode;
    bool m_DisabledTouchFeedback;

    SDL_TouchFingerEvent m_TouchDownEvent[MAX_FINGERS];
    uint64_t m_LeftButtonReleaseDeadline;
    uint64_t m_RightButtonReleaseDeadline;
    uint64_t m_DragDeadline;
    QSet<QPair<SDL_TouchID, SDL_FingerID>> m_ActiveTouches;
    QSet<QPair<SDL_TouchID, SDL_FingerID>> m_NativePens;
    QSet<QPair<SDL_TouchID, SDL_FingerID>> m_NativeTouches;
    char m_AbsoluteButton = 0;
    char m_DragButton;
    int m_NumFingersDown;
    enum { GesturePending, GestureVertical, GestureHorizontal, GestureZoom } m_Gesture = GesturePending;
    QPointF m_FingerPosition[MAX_FINGERS], m_GestureCenter;
    double m_GestureSpan = 0, m_WheelRemainder = 0;

    static const int k_ButtonMap[];
};
