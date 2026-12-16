#pragma once

#include "streaming/framepacing.h"
#include <QObject>
#include <QRect>
#include <QQmlEngine>
#include <QWindow>

class StreamingPreferences : public QObject
{
    Q_OBJECT

public:
    static StreamingPreferences* get(QQmlEngine *qmlEngine = nullptr);

    Q_INVOKABLE static int
    getDefaultBitrate(int width, int height, int fps, bool yuv444);

    Q_INVOKABLE QVariantList windowFrameRates(QWindow* window, bool unlocked) const;
    QVariantList frameRateChoices(const QString& screenName, bool unlocked) const;
    Q_INVOKABLE void resetTouchGamepadLayout();
    Q_INVOKABLE void save();

    void reload();
    StreamingPreferences* copyForSession() const;
    void saveIslandChanges(const QVariantMap& changes);

    enum AudioConfig
    {
        AC_STEREO,
        AC_51_SURROUND,
        AC_71_SURROUND
    };
    Q_ENUM(AudioConfig)

    enum VideoCodecConfig
    {
        VCC_AUTO,
        VCC_FORCE_H264,
        VCC_FORCE_HEVC,
        VCC_FORCE_HEVC_HDR_DEPRECATED, // Kept for backwards compatibility
        VCC_FORCE_AV1
    };
    Q_ENUM(VideoCodecConfig)

    enum VideoDecoderSelection
    {
        VDS_AUTO,
        VDS_FORCE_HARDWARE,
        VDS_FORCE_SOFTWARE
    };
    Q_ENUM(VideoDecoderSelection)

    // Mac only (for now)
    enum RendererSelection
    {
        RS_PROBE_ONLY = -1, // Only valid for probing decoder properties
        RS_AUTO,
        RS_VULKAN,
        RS_METAL,
        RS_AVSBDL
    };
    Q_ENUM(RendererSelection)

    enum WindowMode
    {
        WM_FULLSCREEN,
        WM_FULLSCREEN_DESKTOP,
        WM_WINDOWED
    };
    Q_ENUM(WindowMode)

    enum UIDisplayMode
    {
        UI_WINDOWED,
        UI_MAXIMIZED,
        UI_FULLSCREEN
    };
    Q_ENUM(UIDisplayMode)

    // New entries must go at the end of the enum
    // to avoid renumbering existing entries (which
    // would affect existing user preferences).
    enum Language
    {
        LANG_AUTO,
        LANG_EN,
        LANG_FR,
        LANG_ZH_CN,
        LANG_DE,
        LANG_NB_NO,
        LANG_RU,
        LANG_ES,
        LANG_JA,
        LANG_VI,
        LANG_TH,
        LANG_KO,
        LANG_HU,
        LANG_NL,
        LANG_SV,
        LANG_TR,
        LANG_UK,
        LANG_ZH_TW,
        LANG_PT,
        LANG_PT_BR,
        LANG_EL,
        LANG_IT,
        LANG_HI,
        LANG_PL,
        LANG_CS,
        LANG_HE,
        LANG_CKB,
        LANG_LT,
        LANG_ET,
        LANG_BG,
        LANG_EO,
        LANG_TA,
        LANG_RO,
        LANG_ID,
        LANG_LV,
    };
    Q_ENUM(Language);

    enum CaptureSysKeysMode
    {
        CSK_OFF,
        CSK_FULLSCREEN,
        CSK_ALWAYS,
    };
    Q_ENUM(CaptureSysKeysMode);

    Q_PROPERTY(int width MEMBER width NOTIFY displayModeChanged)
    Q_PROPERTY(int height MEMBER height NOTIFY displayModeChanged)
    Q_PROPERTY(int fps MEMBER fps NOTIFY displayModeChanged)
    Q_PROPERTY(int bitrateKbps MEMBER bitrateKbps NOTIFY bitrateChanged)
    Q_PROPERTY(bool unlockBitrate MEMBER unlockBitrate NOTIFY unlockBitrateChanged)
    Q_PROPERTY(bool autoAdjustBitrate MEMBER autoAdjustBitrate NOTIFY autoAdjustBitrateChanged)
    Q_PROPERTY(bool enableVsync MEMBER enableVsync NOTIFY enableVsyncChanged)
    Q_PROPERTY(bool gameOptimizations MEMBER gameOptimizations NOTIFY gameOptimizationsChanged)
    Q_PROPERTY(bool muteHostAudioOnExit MEMBER muteHostAudioOnExit NOTIFY muteHostAudioOnExitChanged)
    Q_PROPERTY(bool playAudioOnHost MEMBER playAudioOnHost NOTIFY playAudioOnHostChanged)
    Q_PROPERTY(bool multiController MEMBER multiController NOTIFY multiControllerChanged)
    Q_PROPERTY(bool enableMdns MEMBER enableMdns NOTIFY enableMdnsChanged)
    Q_PROPERTY(bool quitAppAfter MEMBER quitAppAfter NOTIFY quitAppAfterChanged)
    Q_PROPERTY(bool absoluteMouseMode MEMBER absoluteMouseMode NOTIFY absoluteMouseModeChanged)
    Q_PROPERTY(bool absoluteTouchMode MEMBER absoluteTouchMode NOTIFY absoluteTouchModeChanged)
    int pacingMode() const { return framePacing ? int(m_PacingMode) : int(FramePacing::MinimumLatency); }
    void setPacingMode(int value);
    Q_PROPERTY(int pacingMode READ pacingMode WRITE setPacingMode NOTIFY framePacingChanged)
    Q_PROPERTY(bool framePacing MEMBER framePacing NOTIFY framePacingChanged)
    Q_PROPERTY(bool connectionWarnings MEMBER connectionWarnings NOTIFY connectionWarningsChanged)
    Q_PROPERTY(bool configurationWarnings MEMBER configurationWarnings NOTIFY configurationWarningsChanged)
    Q_PROPERTY(bool richPresence MEMBER richPresence NOTIFY richPresenceChanged)
    Q_PROPERTY(bool allowSystemAudioEffects MEMBER allowSystemAudioEffects NOTIFY allowSystemAudioEffectsChanged)
    Q_PROPERTY(bool streamMicrophone MEMBER streamMicrophone NOTIFY streamMicrophoneChanged)
    Q_PROPERTY(bool touchGamepadVibration MEMBER touchGamepadVibration NOTIFY touchGamepadVibrationChanged)
    Q_PROPERTY(bool deviceVibrationFallback MEMBER deviceVibrationFallback NOTIFY deviceVibrationFallbackChanged)
    Q_PROPERTY(int deviceVibrationStrength MEMBER deviceVibrationStrength NOTIFY deviceVibrationStrengthChanged)
    Q_PROPERTY(bool autoPictureInPicture MEMBER autoPictureInPicture NOTIFY autoPictureInPictureChanged)
    Q_PROPERTY(bool touchGamepadEnabled MEMBER touchGamepadEnabled NOTIFY touchGamepadEnabledChanged)
    Q_PROPERTY(int touchGamepadOpacity MEMBER touchGamepadOpacity NOTIFY touchGamepadOpacityChanged)
    Q_PROPERTY(bool onlyStickButtons MEMBER onlyStickButtons NOTIFY onlyStickButtonsChanged)
    Q_PROPERTY(bool showGuideButton MEMBER showGuideButton NOTIFY showGuideButtonChanged)
    Q_PROPERTY(bool volumeKeysToHost MEMBER volumeKeysToHost NOTIFY volumeKeysToHostChanged)
    Q_PROPERTY(bool mouseSideButtons MEMBER mouseSideButtons NOTIFY mouseSideButtonsChanged)
    Q_PROPERTY(int gamepadDeadzone MEMBER gamepadDeadzone NOTIFY gamepadDeadzoneChanged)
    Q_PROPERTY(int rumbleStrength MEMBER rumbleStrength NOTIFY rumbleStrengthChanged)
    Q_PROPERTY(bool gamepadSensors MEMBER gamepadSensors NOTIFY gamepadSensorsChanged)
    Q_PROPERTY(bool xboxUsbDriver MEMBER xboxUsbDriver NOTIFY xboxUsbDriverChanged)
    Q_PROPERTY(bool xboxUsbClaimRecognized MEMBER xboxUsbClaimRecognized NOTIFY xboxUsbClaimRecognizedChanged)
    Q_PROPERTY(bool unlockFrameRates MEMBER unlockFrameRates NOTIFY unlockFrameRatesChanged)
    Q_PROPERTY(bool smallBoxArt MEMBER smallBoxArt NOTIFY smallBoxArtChanged)
    Q_PROPERTY(bool deviceMotionFallback MEMBER deviceMotionFallback NOTIFY deviceMotionFallbackChanged)
    Q_PROPERTY(bool gamepadPadMouse MEMBER gamepadPadMouse NOTIFY gamepadPadMouseChanged)
    Q_PROPERTY(bool showLatencySummary MEMBER showLatencySummary NOTIFY showLatencySummaryChanged)
    Q_PROPERTY(bool preferLowerRefreshRate MEMBER preferLowerRefreshRate NOTIFY preferLowerRefreshRateChanged)
    Q_PROPERTY(bool fullRangeVideo MEMBER fullRangeVideo NOTIFY fullRangeVideoChanged)
    Q_PROPERTY(bool stretchVideo MEMBER stretchVideo NOTIFY stretchVideoChanged)
    Q_PROPERTY(int islandKey MEMBER islandKey NOTIFY islandKeyChanged)
    Q_PROPERTY(int islandChord MEMBER islandChord NOTIFY islandChordChanged)
    Q_PROPERTY(int scrollStick MEMBER scrollStick NOTIFY scrollStickChanged)
    Q_PROPERTY(bool gamepadMouse MEMBER gamepadMouse NOTIFY gamepadMouseChanged)
    Q_PROPERTY(bool detectNetworkBlocking MEMBER detectNetworkBlocking NOTIFY detectNetworkBlockingChanged)
    Q_PROPERTY(bool showPerformanceOverlay MEMBER showPerformanceOverlay NOTIFY showPerformanceOverlayChanged)
    Q_PROPERTY(AudioConfig audioConfig MEMBER audioConfig NOTIFY audioConfigChanged)
    Q_PROPERTY(VideoCodecConfig videoCodecConfig MEMBER videoCodecConfig NOTIFY videoCodecConfigChanged)
    Q_PROPERTY(bool enableHdr MEMBER enableHdr NOTIFY enableHdrChanged)
    Q_PROPERTY(bool enableYUV444 MEMBER enableYUV444 NOTIFY enableYUV444Changed)
    Q_PROPERTY(VideoDecoderSelection videoDecoderSelection MEMBER videoDecoderSelection NOTIFY videoDecoderSelectionChanged)
    Q_PROPERTY(RendererSelection rendererSelection MEMBER rendererSelection NOTIFY rendererSelectionChanged)
    Q_PROPERTY(WindowMode windowMode MEMBER windowMode NOTIFY windowModeChanged)
    Q_PROPERTY(WindowMode recommendedFullScreenMode MEMBER recommendedFullScreenMode CONSTANT)
    Q_PROPERTY(UIDisplayMode uiDisplayMode MEMBER uiDisplayMode NOTIFY uiDisplayModeChanged)
    Q_PROPERTY(bool swapMouseButtons MEMBER swapMouseButtons NOTIFY mouseButtonsChanged)
    Q_PROPERTY(bool muteOnFocusLoss MEMBER muteOnFocusLoss NOTIFY muteOnFocusLossChanged)
    Q_PROPERTY(bool backgroundGamepad MEMBER backgroundGamepad NOTIFY backgroundGamepadChanged)
    Q_PROPERTY(bool reverseScrollDirection MEMBER reverseScrollDirection NOTIFY reverseScrollDirectionChanged)
    Q_PROPERTY(bool swapFaceButtons MEMBER swapFaceButtons NOTIFY swapFaceButtonsChanged)
    Q_PROPERTY(bool keepAwake MEMBER keepAwake NOTIFY keepAwakeChanged)
    Q_PROPERTY(CaptureSysKeysMode captureSysKeysMode MEMBER captureSysKeysMode NOTIFY captureSysKeysModeChanged)
    Q_PROPERTY(Language language MEMBER language NOTIFY languageChanged);

    Q_INVOKABLE bool retranslate();

    // Directly accessible members for preferences
    int width;
    int height;
    int fps;
    int bitrateKbps;
    bool unlockBitrate;
    bool autoAdjustBitrate;
    bool enableVsync;
    bool gameOptimizations;
    bool muteHostAudioOnExit;
    bool playAudioOnHost;
    bool multiController;
    bool enableMdns;
    bool quitAppAfter;
    bool absoluteMouseMode;
    bool absoluteTouchMode;
    bool framePacing;
    bool connectionWarnings;
    bool configurationWarnings;
    bool richPresence;
    bool allowSystemAudioEffects;
    bool streamMicrophone;
    bool touchGamepadVibration;
    bool deviceVibrationFallback;
    int deviceVibrationStrength;
    bool autoPictureInPicture;
    bool touchGamepadEnabled;
    int touchGamepadOpacity;
    bool onlyStickButtons;
    bool showGuideButton;
    bool volumeKeysToHost;
    bool mouseSideButtons;
    int gamepadDeadzone;
    int rumbleStrength;
    bool gamepadSensors;
    bool xboxUsbDriver;
    bool xboxUsbClaimRecognized;
    bool unlockFrameRates;
    bool smallBoxArt;
    bool deviceMotionFallback;
    bool gamepadPadMouse;
    bool showLatencySummary;
    bool preferLowerRefreshRate;
    bool fullRangeVideo;
    bool stretchVideo;
    int islandKey;
    int islandChord;
    int scrollStick;
    bool gamepadMouse;
    bool detectNetworkBlocking;
    bool showPerformanceOverlay;
    bool swapMouseButtons;
    bool muteOnFocusLoss;
    bool backgroundGamepad;
    bool reverseScrollDirection;
    bool swapFaceButtons;
    bool keepAwake;
    int packetSize;
    AudioConfig audioConfig;
    VideoCodecConfig videoCodecConfig;
    bool enableHdr;
    bool enableYUV444;
    VideoDecoderSelection videoDecoderSelection;
    WindowMode windowMode;
    WindowMode recommendedFullScreenMode;
    UIDisplayMode uiDisplayMode;
    Language language;
    CaptureSysKeysMode captureSysKeysMode;
    RendererSelection rendererSelection;

signals:
    void displayModeChanged();
    void bitrateChanged();
    void unlockBitrateChanged();
    void autoAdjustBitrateChanged();
    void enableVsyncChanged();
    void gameOptimizationsChanged();
    void muteHostAudioOnExitChanged();
    void playAudioOnHostChanged();
    void multiControllerChanged();
    void unsupportedFpsChanged();
    void enableMdnsChanged();
    void quitAppAfterChanged();
    void absoluteMouseModeChanged();
    void absoluteTouchModeChanged();
    void audioConfigChanged();
    void videoCodecConfigChanged();
    void enableHdrChanged();
    void enableYUV444Changed();
    void videoDecoderSelectionChanged();
    void uiDisplayModeChanged();
    void windowModeChanged();
    void framePacingChanged();
    void connectionWarningsChanged();
    void configurationWarningsChanged();
    void richPresenceChanged();
    void allowSystemAudioEffectsChanged();
    void streamMicrophoneChanged();
    void touchGamepadVibrationChanged();
    void deviceVibrationFallbackChanged();
    void deviceVibrationStrengthChanged();
    void autoPictureInPictureChanged();
    void touchGamepadEnabledChanged();
    void touchGamepadOpacityChanged();
    void onlyStickButtonsChanged();
    void showGuideButtonChanged();
    void volumeKeysToHostChanged();
    void mouseSideButtonsChanged();
    void gamepadDeadzoneChanged();
    void rumbleStrengthChanged();
    void gamepadSensorsChanged();
    void xboxUsbDriverChanged();
    void xboxUsbClaimRecognizedChanged();
    void unlockFrameRatesChanged();
    void smallBoxArtChanged();
    void deviceMotionFallbackChanged();
    void gamepadPadMouseChanged();
    void showLatencySummaryChanged();
    void preferLowerRefreshRateChanged();
    void fullRangeVideoChanged();
    void stretchVideoChanged();
    void islandKeyChanged();
    void islandChordChanged();
    void scrollStickChanged();
    void gamepadMouseChanged();
    void detectNetworkBlockingChanged();
    void showPerformanceOverlayChanged();
    void mouseButtonsChanged();
    void muteOnFocusLossChanged();
    void backgroundGamepadChanged();
    void reverseScrollDirectionChanged();
    void swapFaceButtonsChanged();
    void captureSysKeysModeChanged();
    void keepAwakeChanged();
    void languageChanged();
    void rendererSelectionChanged();

private:
    explicit StreamingPreferences(QQmlEngine *qmlEngine);

    QString getSuffixFromLanguage(Language lang);

    FramePacing::Mode m_PacingMode = FramePacing::Balanced;
    QQmlEngine* m_QmlEngine;
};

