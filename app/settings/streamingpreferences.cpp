#include "streamingpreferences.h"
#include "utils.h"

#include <QSettings>
#include <QGuiApplication>
#include <QScreen>
#include <QMetaProperty>
#include <QTranslator>
#include <QCoreApplication>
#include <QLocale>
#include <QReadWriteLock>
#include <QtMath>

#include <QtDebug>
#ifdef Q_OS_WIN
#include <Windows.h>
#endif

QVariantList StreamingPreferences::windowFrameRates(QWindow* window, bool unlocked) const
{
    QString device;
#ifdef Q_OS_WIN
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof(monitor);
    if (window && GetMonitorInfoW(MonitorFromWindow(reinterpret_cast<HWND>(window->winId()), MONITOR_DEFAULTTONEAREST), &monitor))
        device = QString::fromWCharArray(monitor.szDevice);
#else
    Q_UNUSED(window);
#endif
    return frameRateChoices(device, unlocked);
}

QVariantList StreamingPreferences::frameRateChoices(const QString& screenName, bool unlocked) const
{
    int maximum = 0;
#ifdef Q_OS_WIN
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    const auto device = reinterpret_cast<const wchar_t*>(screenName.utf16());
    for (DWORD i = 0; EnumDisplaySettingsW(screenName.isEmpty() ? nullptr : device, i, &mode); ++i)
        maximum = qMax(maximum, int(mode.dmDisplayFrequency));
#else
    Q_UNUSED(screenName);
#endif
    QVariantList choices{30, 60};
    if (unlocked || maximum >= 88) choices.append(90);
    if (unlocked || maximum >= 118) choices.append(120);
    if (maximum > 1 && !choices.contains(maximum)) choices.append(maximum);
    std::sort(choices.begin(), choices.end(), [](const QVariant& a, const QVariant& b) { return a.toInt() < b.toInt(); });
    return choices;
}

#define SER_STREAMSETTINGS "streamsettings"
#define SER_WIDTH "width"
#define SER_HEIGHT "height"
#define SER_FPS "fps"
#define SER_BITRATE "bitrate"
#define SER_UNLOCK_BITRATE "unlockbitrate"
#define SER_AUTOADJUSTBITRATE "autoadjustbitrate"
#define SER_FULLSCREEN "fullscreen"
#define SER_VSYNC "vsync"
#define SER_GAMEOPTS "gameopts"
#define SER_HOSTAUDIO "hostaudio"
#define SER_MULTICONT "multicontroller"
#define SER_AUDIOCFG "audiocfg"
#define SER_VIDEOCFG "videocfg"
#define SER_HDR "hdr"
#define SER_YUV444 "yuv444"
#define SER_VIDEODEC "videodec"
#define SER_WINDOWMODE "windowmode"
#define SER_MDNS "mdns"
#define SER_QUITAPPAFTER "quitAppAfter"
#define SER_ABSMOUSEMODE "mouseacceleration"
#define SER_ABSTOUCHMODE "abstouchmode"
#define SER_STARTWINDOWED "startwindowed"
#define SER_FRAMEPACING "framepacing"
#define SER_CONNWARNINGS "connwarnings"
#define SER_CONFWARNINGS "confwarnings"
#define SER_UIDISPLAYMODE "uidisplaymode"
#define SER_RICHPRESENCE "richpresence"
#define SER_GAMEPADMOUSE "gamepadmouse"
#define SER_DEFAULTVER "defaultver"
#define SER_PACKETSIZE "packetsize"
#define SER_DETECTNETBLOCKING "detectnetblocking"
#define SER_SHOWPERFOVERLAY "showperfoverlay"
#define SER_SWAPMOUSEBUTTONS "swapmousebuttons"
#define SER_MUTEONFOCUSLOSS "muteonfocusloss"
#define SER_BACKGROUNDGAMEPAD "backgroundgamepad"
#define SER_REVERSESCROLL "reversescroll"
#define SER_SWAPFACEBUTTONS "swapfacebuttons"
#define SER_CAPTURESYSKEYS "capturesyskeys"
#define SER_KEEPAWAKE "keepawake"
#define SER_LANGUAGE "language"
#define SER_RENDERER "renderer"

#define CURRENT_DEFAULT_VER 2

static StreamingPreferences* s_GlobalPrefs;

Q_GLOBAL_STATIC(QReadWriteLock, s_GlobalPrefsLock)

StreamingPreferences::StreamingPreferences(QQmlEngine *qmlEngine)
    : m_QmlEngine(qmlEngine)
{
    reload();
}

StreamingPreferences* StreamingPreferences::get(QQmlEngine *qmlEngine)
{
    {
        QReadLocker readGuard(s_GlobalPrefsLock);

        // If we have a preference object and it's associated with a QML engine or
        // if the caller didn't specify a QML engine, return the existing object.
        if (s_GlobalPrefs && (s_GlobalPrefs->m_QmlEngine || !qmlEngine)) {
            // The lifetime logic here relies on the QML engine also being a singleton.
            Q_ASSERT(!qmlEngine || s_GlobalPrefs->m_QmlEngine == qmlEngine);
            return s_GlobalPrefs;
        }
    }

    {
        QWriteLocker writeGuard(s_GlobalPrefsLock);

        // If we already have an preference object but the QML engine is now available,
        // associate the QML engine with the preferences.
        if (s_GlobalPrefs) {
            if (!s_GlobalPrefs->m_QmlEngine) {
                s_GlobalPrefs->m_QmlEngine = qmlEngine;
            }
            else {
                // We could reach this codepath if another thread raced with us
                // and created the object while we were outside the pref lock.
                Q_ASSERT(!qmlEngine || s_GlobalPrefs->m_QmlEngine == qmlEngine);
            }
        }
        else {
            s_GlobalPrefs = new StreamingPreferences(qmlEngine);
        }

        return s_GlobalPrefs;
    }
}

void StreamingPreferences::setPacingMode(int value)
{
    if (value < FramePacing::MinimumLatency || value > FramePacing::MaximumSmoothness || value == pacingMode()) return;
    framePacing = value != FramePacing::MinimumLatency;
    m_PacingMode = framePacing ? FramePacing::Mode(value) : FramePacing::Balanced;
    emit framePacingChanged();
}

void StreamingPreferences::reload()
{
    QSettings settings;

    int defaultVer = settings.value(SER_DEFAULTVER, 0).toInt();

#ifdef Q_OS_DARWIN
    recommendedFullScreenMode = WindowMode::WM_FULLSCREEN_DESKTOP;
#else
    // Wayland doesn't support modesetting, so use fullscreen desktop mode
    // unless we have a slow GPU (which can take advantage of wp_viewporter
    // to reduce GPU load with lower resolution video streams).
    if (WMUtils::isRunningWayland() && !WMUtils::isGpuSlow()) {
        recommendedFullScreenMode = WindowMode::WM_FULLSCREEN_DESKTOP;
    }
    else {
        recommendedFullScreenMode = WindowMode::WM_FULLSCREEN;
    }
#endif

#ifdef Q_OS_WIN
    constexpr bool windowsClient = true;
#else
    constexpr bool windowsClient = false;
#endif
    width = settings.value(SER_WIDTH, windowsClient ? 1280 : 1920).toInt();
    height = settings.value(SER_HEIGHT, windowsClient ? 720 : 1080).toInt();
    fps = settings.value(SER_FPS, 60).toInt();
    enableYUV444 = settings.value(SER_YUV444, false).toBool();
    bitrateKbps = settings.value(SER_BITRATE, getDefaultBitrate(width, height, fps, enableYUV444)).toInt();
    unlockBitrate = settings.value(SER_UNLOCK_BITRATE, false).toBool();
    autoAdjustBitrate = settings.value(SER_AUTOADJUSTBITRATE, true).toBool();
    enableVsync = settings.value(SER_VSYNC, true).toBool();
    gameOptimizations = settings.value(SER_GAMEOPTS, true).toBool();
    muteHostAudioOnExit = settings.value("muteHostAudioOnExit", false).toBool();
    playAudioOnHost = settings.value(SER_HOSTAUDIO, false).toBool();
    multiController = settings.value(SER_MULTICONT, true).toBool();
    enableMdns = settings.value(SER_MDNS, true).toBool();
    quitAppAfter = settings.value(SER_QUITAPPAFTER, false).toBool();
    absoluteMouseMode = settings.value(SER_ABSMOUSEMODE, false).toBool();
    absoluteTouchMode = settings.value(SER_ABSTOUCHMODE, !windowsClient).toBool();
    framePacing = settings.value(SER_FRAMEPACING, false).toBool();
    m_PacingMode = FramePacing::Balanced;
    int storedMode = settings.value("pacingMode", int(framePacing ? FramePacing::Balanced : FramePacing::MinimumLatency)).toInt();
    setPacingMode(qBound(0, storedMode, 3));
    connectionWarnings = settings.value(SER_CONNWARNINGS, true).toBool();
    configurationWarnings = settings.value(SER_CONFWARNINGS, true).toBool();
    richPresence = settings.value(SER_RICHPRESENCE, true).toBool();
    allowSystemAudioEffects = settings.value("allowSystemAudioEffects", false).toBool();
    streamMicrophone = settings.value("streamMicrophone", false).toBool();
    touchGamepadVibration = settings.value("touchGamepadVibration", true).toBool();
    deviceVibrationFallback = settings.value("deviceVibrationFallback", false).toBool();
    deviceVibrationStrength = qBound(0, settings.value("deviceVibrationStrength", 100).toInt(), 200);
    autoPictureInPicture = settings.value("autoPictureInPicture", false).toBool();
    touchGamepadEnabled = settings.value("touchGamepadEnabled", false).toBool();
    touchGamepadOpacity = qBound(0, settings.value("touchGamepadOpacity", 90).toInt(), 100);
    onlyStickButtons = settings.value("onlyStickButtons", false).toBool();
    showGuideButton = settings.value("showGuideButton", true).toBool();
    volumeKeysToHost = settings.value("volumeKeysToHost", false).toBool();
    mouseSideButtons = settings.value("mouseSideButtons", !windowsClient).toBool();
    gamepadDeadzone = qBound(0, settings.value("gamepadDeadzone", windowsClient ? 7 : 0).toInt(), 50);
    rumbleStrength = qBound(0, settings.value("rumbleStrength", 100).toInt(), 100);
    gamepadSensors = settings.value("gamepadSensors", true).toBool();
    xboxUsbDriver = settings.value("xboxUsbDriver", true).toBool();
    xboxUsbClaimRecognized = settings.value("xboxUsbClaimRecognized", false).toBool();
    const auto* screen = QGuiApplication::primaryScreen();
    const auto size = screen ? screen->size() : QSize();
    smallBoxArt = settings.value("smallBoxArt", size.isValid() && qMin(size.width(), size.height()) < 500).toBool();
    unlockFrameRates = settings.value("unlockFrameRates", false).toBool();
    deviceMotionFallback = settings.value("deviceMotionFallback", false).toBool();
    gamepadPadMouse = settings.value("gamepadPadMouse", false).toBool();
    showLatencySummary = settings.value("showLatencySummary", false).toBool();
    preferLowerRefreshRate = settings.value("preferLowerRefreshRate", false).toBool();
    fullRangeVideo = settings.value("fullRangeVideo", false).toBool();
    stretchVideo = settings.value("stretchVideo", false).toBool();
    islandKey = qBound(0, settings.value("islandKey", 0).toInt(), 1);
    islandChord = qBound(0, settings.value("islandChord", 0).toInt(), 1);
    scrollStick = qBound(0, settings.value("scrollStick", windowsClient ? 1 : 0).toInt(), 2);
    gamepadMouse = settings.value(SER_GAMEPADMOUSE, true).toBool();
    detectNetworkBlocking = settings.value(SER_DETECTNETBLOCKING, true).toBool();
    showPerformanceOverlay = settings.value(SER_SHOWPERFOVERLAY, false).toBool();
    packetSize = settings.value(SER_PACKETSIZE, 0).toInt();
    swapMouseButtons = settings.value(SER_SWAPMOUSEBUTTONS, false).toBool();
    muteOnFocusLoss = settings.value(SER_MUTEONFOCUSLOSS, false).toBool();
    backgroundGamepad = settings.value(SER_BACKGROUNDGAMEPAD, false).toBool();
    reverseScrollDirection = settings.value(SER_REVERSESCROLL, false).toBool();
    swapFaceButtons = settings.value(SER_SWAPFACEBUTTONS, false).toBool();
    keepAwake = settings.value(SER_KEEPAWAKE, true).toBool();
    enableHdr = settings.value(SER_HDR, false).toBool();
    captureSysKeysMode = static_cast<CaptureSysKeysMode>(settings.value(SER_CAPTURESYSKEYS,
                                                         static_cast<int>(CaptureSysKeysMode::CSK_OFF)).toInt());
    audioConfig = static_cast<AudioConfig>(settings.value(SER_AUDIOCFG,
                                                  static_cast<int>(AudioConfig::AC_STEREO)).toInt());
    videoCodecConfig = static_cast<VideoCodecConfig>(settings.value(SER_VIDEOCFG,
                                                  static_cast<int>(VideoCodecConfig::VCC_AUTO)).toInt());
    videoDecoderSelection = static_cast<VideoDecoderSelection>(settings.value(SER_VIDEODEC,
                                                  static_cast<int>(VideoDecoderSelection::VDS_AUTO)).toInt());
    rendererSelection = static_cast<RendererSelection>(settings.value(SER_RENDERER,
                                                  static_cast<int>(RendererSelection::RS_AUTO)).toInt());
    windowMode = static_cast<WindowMode>(settings.value(SER_WINDOWMODE,
                                                        // Try to load from the old preference value too
                                                        static_cast<int>(settings.value(SER_FULLSCREEN, true).toBool() ?
                                                                             recommendedFullScreenMode : WindowMode::WM_WINDOWED)).toInt());
    uiDisplayMode = static_cast<UIDisplayMode>(settings.value(SER_UIDISPLAYMODE,
                                               static_cast<int>(settings.value(SER_STARTWINDOWED, true).toBool() ? UIDisplayMode::UI_WINDOWED
                                                                                                                 : UIDisplayMode::UI_MAXIMIZED)).toInt());
    language = static_cast<Language>(settings.value(SER_LANGUAGE,
                                                    static_cast<int>(Language::LANG_AUTO)).toInt());


    // Perform default settings updates as required based on last default version
    if (defaultVer < 1) {
#ifdef Q_OS_DARWIN
        // Update window mode setting on macOS from full-screen (old default) to borderless windowed (new default)
        if (windowMode == WindowMode::WM_FULLSCREEN) {
            windowMode = WindowMode::WM_FULLSCREEN_DESKTOP;
        }
#endif
    }
    if (defaultVer < 2) {
        if (windowMode == WindowMode::WM_FULLSCREEN && WMUtils::isRunningWayland()) {
            windowMode = WindowMode::WM_FULLSCREEN_DESKTOP;
        }
    }

    // Fixup VCC value to the new settings format with codec and HDR separate
    if (videoCodecConfig == VCC_FORCE_HEVC_HDR_DEPRECATED) {
        videoCodecConfig = VCC_AUTO;
        enableHdr = true;
    }
}

bool StreamingPreferences::retranslate()
{
    static QTranslator* translator = nullptr;

#if QT_VERSION < QT_VERSION_CHECK(5, 10, 0)
    if (m_QmlEngine != nullptr) {
        // Dynamic retranslation is not supported until Qt 5.10
        return false;
    }
#endif

    QTranslator* newTranslator = new QTranslator();
    QString languageSuffix = getSuffixFromLanguage(language);

    // Remove the old translator, even if we can't load a new one.
    // Otherwise we'll be stuck with the old translated values instead
    // of defaulting to English.
    if (translator != nullptr) {
        QCoreApplication::removeTranslator(translator);
        delete translator;
        translator = nullptr;
    }

    if (newTranslator->load(QString(":/languages/qml_") + languageSuffix)) {
        qInfo() << "Successfully loaded translation for" << languageSuffix;

        translator = newTranslator;
        QCoreApplication::installTranslator(translator);
    }
    else {
        qInfo() << "No translation available for" << languageSuffix;
        delete newTranslator;
    }

    if (m_QmlEngine != nullptr) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
        // This is a dynamic retranslation from the settings page.
        // We have to kick the QML engine into reloading our text.
        m_QmlEngine->retranslate();
#else
        // Unreachable below Qt 5.10 due to the check above
        Q_ASSERT(false);
#endif
    }
    else {
        // This is a translation from a non-QML context, which means
        // it is probably app startup. There's nothing to refresh.
    }

    return true;
}

QString StreamingPreferences::getSuffixFromLanguage(StreamingPreferences::Language lang)
{
    switch (lang)
    {
    case LANG_DE:
        return "de";
    case LANG_EN:
        return "en";
    case LANG_FR:
        return "fr";
    case LANG_ZH_CN:
        return "zh_CN";
    case LANG_NB_NO:
        return "nb_NO";
    case LANG_RU:
        return "ru";
    case LANG_ES:
        return "es";
    case LANG_JA:
        return "ja";
    case LANG_VI:
        return "vi";
    case LANG_TH:
        return "th";
    case LANG_KO:
        return "ko";
    case LANG_HU:
        return "hu";
    case LANG_NL:
        return "nl";
    case LANG_SV:
        return "sv";
    case LANG_TR:
        return "tr";
    case LANG_UK:
        return "uk";
    case LANG_ZH_TW:
        return "zh_TW";
    case LANG_PT:
        return "pt";
    case LANG_PT_BR:
        return "pt_BR";
    case LANG_EL:
        return "el";
    case LANG_IT:
        return "it";
    case LANG_HI:
        return "hi";
    case LANG_PL:
        return "pl";
    case LANG_CS:
        return "cs";
    case LANG_HE:
        return "he";
    case LANG_CKB:
        return "ckb";
    case LANG_LT:
        return "lt";
    case LANG_ET:
        return "et";
    case LANG_BG:
        return "bg";
    case LANG_EO:
        return "eo";
    case LANG_TA:
        return "ta";
    case LANG_RO: return "ro";
    case LANG_ID: return "id";
    case LANG_LV: return "lv";
    case LANG_AUTO:
    default:
        return QLocale::system().name();
    }
}

StreamingPreferences* StreamingPreferences::copyForSession() const
{
    auto* copy = new StreamingPreferences(nullptr);
    for (int i = staticMetaObject.propertyOffset(); i < staticMetaObject.propertyCount(); ++i) {
        const auto prop = staticMetaObject.property(i);
        if (prop.isWritable()) prop.write(copy, prop.read(this));
    }
    return copy;
}

void StreamingPreferences::saveIslandChanges(const QVariantMap& changes)
{
    // CLI sessions may have temporary overrides. Persist only settings explicitly edited.
    static const QHash<QString, QString> keys {
        {"width", SER_WIDTH}, {"height", SER_HEIGHT}, {"videoCodecConfig", SER_VIDEOCFG},
        {"audioConfig", SER_AUDIOCFG}, {"enableHdr", SER_HDR}, {"framePacing", SER_FRAMEPACING}, {"pacingMode", "pacingMode"},
        {"playAudioOnHost", SER_HOSTAUDIO}, {"gameOptimizations", SER_GAMEOPTS},
        {"muteHostAudioOnExit", "muteHostAudioOnExit"}, {"absoluteMouseMode", SER_ABSMOUSEMODE},
        {"absoluteTouchMode", SER_ABSTOUCHMODE}, {"swapMouseButtons", SER_SWAPMOUSEBUTTONS},
        {"swapFaceButtons", SER_SWAPFACEBUTTONS}, {"gamepadMouse", SER_GAMEPADMOUSE},
        {"allowSystemAudioEffects", "allowSystemAudioEffects"},
        {"touchGamepadVibration", "touchGamepadVibration"},
        {"deviceVibrationFallback", "deviceVibrationFallback"},
        {"deviceVibrationStrength", "deviceVibrationStrength"},
        {"autoPictureInPicture", "autoPictureInPicture"},
        {"touchGamepadEnabled", "touchGamepadEnabled"},
        {"touchGamepadOpacity", "touchGamepadOpacity"},
        {"onlyStickButtons", "onlyStickButtons"},
        {"showGuideButton", "showGuideButton"},
        {"mouseSideButtons", "mouseSideButtons"},
        {"gamepadDeadzone", "gamepadDeadzone"},
        {"rumbleStrength", "rumbleStrength"},
        {"volumeKeysToHost", "volumeKeysToHost"},
        {"gamepadSensors", "gamepadSensors"},
        {"unlockFrameRates", "unlockFrameRates"},
        {"deviceMotionFallback", "deviceMotionFallback"},
        {"gamepadPadMouse", "gamepadPadMouse"},
        {"fullRangeVideo", "fullRangeVideo"},
        {"stretchVideo", "stretchVideo"},
        {"islandKey", "islandKey"},
        {"islandChord", "islandChord"},
        {"scrollStick", "scrollStick"},
        {"showPerformanceOverlay", SER_SHOWPERFOVERLAY}
    };
    QSettings settings;
    for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        if (keys.contains(it.key()) && setProperty(it.key().toLatin1().constData(), it.value()))
            settings.setValue(keys.value(it.key()), it.value());
    }
}

void StreamingPreferences::resetTouchGamepadLayout()
{
    QSettings().remove("touchGamepadLayout");
}

void StreamingPreferences::save()
{
    QSettings settings;

    settings.setValue(SER_WIDTH, width);
    settings.setValue(SER_HEIGHT, height);
    settings.setValue(SER_FPS, fps);
    settings.setValue(SER_BITRATE, bitrateKbps);
    settings.setValue(SER_UNLOCK_BITRATE, unlockBitrate);
    settings.setValue(SER_AUTOADJUSTBITRATE, autoAdjustBitrate);
    settings.setValue(SER_VSYNC, enableVsync);
    settings.setValue(SER_GAMEOPTS, gameOptimizations);
    settings.setValue("muteHostAudioOnExit", muteHostAudioOnExit);
    settings.setValue(SER_HOSTAUDIO, playAudioOnHost);
    settings.setValue(SER_MULTICONT, multiController);
    settings.setValue(SER_MDNS, enableMdns);
    settings.setValue(SER_QUITAPPAFTER, quitAppAfter);
    settings.setValue(SER_ABSMOUSEMODE, absoluteMouseMode);
    settings.setValue(SER_ABSTOUCHMODE, absoluteTouchMode);
    settings.setValue(SER_FRAMEPACING, framePacing);
    settings.setValue("pacingMode", pacingMode());
    settings.setValue(SER_CONNWARNINGS, connectionWarnings);
    settings.setValue(SER_CONFWARNINGS, configurationWarnings);
    settings.setValue(SER_RICHPRESENCE, richPresence);
    settings.setValue("allowSystemAudioEffects", allowSystemAudioEffects);
    settings.setValue("streamMicrophone", streamMicrophone);
    settings.setValue("touchGamepadVibration", touchGamepadVibration);
    settings.setValue("deviceVibrationFallback", deviceVibrationFallback);
    settings.setValue("deviceVibrationStrength", deviceVibrationStrength);
    settings.setValue("autoPictureInPicture", autoPictureInPicture);
    settings.setValue("touchGamepadEnabled", touchGamepadEnabled);
    settings.setValue("touchGamepadOpacity", touchGamepadOpacity);
    settings.setValue("onlyStickButtons", onlyStickButtons);
    settings.setValue("showGuideButton", showGuideButton);
    settings.setValue("volumeKeysToHost", volumeKeysToHost);
    settings.setValue("mouseSideButtons", mouseSideButtons);
    settings.setValue("gamepadDeadzone", gamepadDeadzone);
    settings.setValue("rumbleStrength", rumbleStrength);
    settings.setValue("gamepadSensors", gamepadSensors);
    settings.setValue("xboxUsbDriver", xboxUsbDriver);
    settings.setValue("xboxUsbClaimRecognized", xboxUsbClaimRecognized);
    settings.setValue("smallBoxArt", smallBoxArt);
    settings.setValue("unlockFrameRates", unlockFrameRates);
    settings.setValue("deviceMotionFallback", deviceMotionFallback);
    settings.setValue("gamepadPadMouse", gamepadPadMouse);
    settings.setValue("showLatencySummary", showLatencySummary);
    settings.setValue("preferLowerRefreshRate", preferLowerRefreshRate);
    settings.setValue("fullRangeVideo", fullRangeVideo);
    settings.setValue("stretchVideo", stretchVideo);
    settings.setValue("islandKey", islandKey);
    settings.setValue("islandChord", islandChord);
    settings.setValue("scrollStick", scrollStick);
    settings.setValue(SER_GAMEPADMOUSE, gamepadMouse);
    settings.setValue(SER_PACKETSIZE, packetSize);
    settings.setValue(SER_DETECTNETBLOCKING, detectNetworkBlocking);
    settings.setValue(SER_SHOWPERFOVERLAY, showPerformanceOverlay);
    settings.setValue(SER_AUDIOCFG, static_cast<int>(audioConfig));
    settings.setValue(SER_HDR, enableHdr);
    settings.setValue(SER_YUV444, enableYUV444);
    settings.setValue(SER_VIDEOCFG, static_cast<int>(videoCodecConfig));
    settings.setValue(SER_VIDEODEC, static_cast<int>(videoDecoderSelection));
    settings.setValue(SER_RENDERER, static_cast<int>(rendererSelection));
    settings.setValue(SER_WINDOWMODE, static_cast<int>(windowMode));
    settings.setValue(SER_UIDISPLAYMODE, static_cast<int>(uiDisplayMode));
    settings.setValue(SER_LANGUAGE, static_cast<int>(language));
    settings.setValue(SER_DEFAULTVER, CURRENT_DEFAULT_VER);
    settings.setValue(SER_SWAPMOUSEBUTTONS, swapMouseButtons);
    settings.setValue(SER_MUTEONFOCUSLOSS, muteOnFocusLoss);
    settings.setValue(SER_BACKGROUNDGAMEPAD, backgroundGamepad);
    settings.setValue(SER_REVERSESCROLL, reverseScrollDirection);
    settings.setValue(SER_SWAPFACEBUTTONS, swapFaceButtons);
    settings.setValue(SER_CAPTURESYSKEYS, captureSysKeysMode);
    settings.setValue(SER_KEEPAWAKE, keepAwake);
}

int StreamingPreferences::getDefaultBitrate(int width, int height, int fps, bool yuv444)
{
    // Don't scale bitrate linearly beyond 60 FPS. It's definitely not a linear
    // bitrate increase for frame rate once we get to values that high.
    float frameRateFactor = (fps <= 60 ? fps : (qSqrt(fps / 60.f) * 60.f)) / 30.f;

    // TODO: Collect some empirical data to see if these defaults make sense.
    // We're just using the values that the Shield used, as we have for years.
    static const struct resTable {
        int pixels;
        int factor;
    } resTable[] {
        { 640 * 360, 1 },
        { 854 * 480, 2 },
        { 1280 * 720, 5 },
        { 1920 * 1080, 10 },
        { 2560 * 1440, 20 },
        { 3840 * 2160, 40 },
        { -1, -1 },
    };

    // Calculate the resolution factor by linear interpolation of the resolution table
    float resolutionFactor;
    int pixels = width * height;
    for (int i = 0;; i++) {
        if (pixels == resTable[i].pixels) {
            // We can bail immediately for exact matches
            resolutionFactor = resTable[i].factor;
            break;
        }
        else if (pixels < resTable[i].pixels) {
            if (i == 0) {
                // Never go below the lowest resolution entry
                resolutionFactor = resTable[i].factor;
            }
            else {
                // Interpolate between the entry greater than the chosen resolution (i) and the entry less than the chosen resolution (i-1)
                resolutionFactor = ((float)(pixels - resTable[i-1].pixels) / (resTable[i].pixels - resTable[i-1].pixels)) * (resTable[i].factor - resTable[i-1].factor) + resTable[i-1].factor;
            }
            break;
        }
        else if (resTable[i].pixels == -1) {
            // Never go above the highest resolution entry
            resolutionFactor = resTable[i-1].factor;
            break;
        }
    }

    if (yuv444) {
        // This is rough estimation based on the fact that 4:4:4 doubles the amount of raw YUV data compared to 4:2:0
        resolutionFactor *= 2;
    }

    return qRound(resolutionFactor * frameRateFactor) * 1000;
}
