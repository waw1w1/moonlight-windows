#include "session.h"
#include "backend/boxartmanager.h"
#include "backend/systemproperties.h"
#include "streamutils.h"
#include "settings/superscreen.h"
#include "utils.h"
#include <QImageReader>
#include <QQmlContext>
#include <QQuickItem>
#include <QRegion>
#include <QKeyEvent>
#include <algorithm>
#include <memory>
#include <QGuiApplication>
#include <QScreen>
#ifdef Q_OS_WIN
#include <SDL_syswm.h>
#include <QFileInfo>
#include <QProcess>
#endif

QVariantMap Session::cachedCover() const
{
    const QUrl url = BoxArtManager::cachedBoxArt(m_Computer, m_App.id);
    if (url.isEmpty()) return {};

    QImageReader reader(url.toLocalFile());
    const QSize size = reader.size();
    reader.setScaledSize(QSize(12, 18));
    const QImage sample = reader.read();
    if (sample.isNull() || size.isEmpty()) return {};

    auto average = [&sample](int firstRow, int lastRow) {
        int red = 0, green = 0, blue = 0;
        for (int y = firstRow; y < lastRow; ++y) {
            for (int x = 0; x < sample.width(); ++x) {
                const QRgb pixel = sample.pixel(x, y);
                red += qRed(pixel);
                green += qGreen(pixel);
                blue += qBlue(pixel);
            }
        }
        const int count = (lastRow - firstRow) * sample.width();
        return QColor(red / count, green / count, blue / count).name();
    };
    QColor accent;
    int bestScore = -1;
    for (int y = 0; y < sample.height(); ++y) {
        for (int x = 0; x < sample.width(); ++x) {
            const QColor color = sample.pixelColor(x, y);
            const int high = std::max({color.red(), color.green(), color.blue()});
            const int low = std::min({color.red(), color.green(), color.blue()});
            const int score = (high - low) * high;
            if (score > bestScore) {
                bestScore = score;
                accent = color;
            }
        }
    }
    return {{"url", url}, {"size", size}, {"colors", QStringList{
        average(0, 18), average(0, 6), accent.name(), average(12, 18)}}};
}

QRect Session::streamWindowGeometry(SDL_Window* window)
{
#ifdef Q_OS_WIN
    // Qt positions overlays in logical units, including on mixed-DPI desktops.
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (SDL_GetWindowWMInfo(window, &info) && info.subsystem == SDL_SYSWM_WINDOWS) {
        HWND hwnd = info.info.win.window;
        MONITORINFOEXW monitor{};
        monitor.cbSize = sizeof(monitor);
        POINT origin{};
        RECT client{};
        if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor) &&
            ClientToScreen(hwnd, &origin) && GetClientRect(hwnd, &client)) {
            for (QScreen* screen : QGuiApplication::screens()) {
                if (screen->name() != QString::fromWCharArray(monitor.szDevice)) continue;
                const qreal scale = screen->devicePixelRatio();
                QPoint offset(qRound((origin.x - monitor.rcMonitor.left) / scale),
                              qRound((origin.y - monitor.rcMonitor.top) / scale));
                QSize size(qRound(client.right / scale), qRound(client.bottom / scale));
                return QRect(screen->geometry().topLeft() + offset, size);
            }
        }
    }
#endif
    int x, y, width, height;
    SDL_GetWindowPosition(window, &x, &y);
    SDL_GetWindowSize(window, &width, &height);
    return QRect(x, y, width, height);
}

QVariantMap Session::displayConfig() const
{
    return SuperScreen::load(m_Computer->uuid).values();
}

void Session::applyDisplay(bool enabled, QString mode, int width, int height, int hz)
{
    SuperScreen config{enabled, mode, width, height, hz};
    if (!hasSuperScreen() || !config.valid() || m_DisplayPending) {
        emit screenApplied(tr("Unable to apply these display settings."));
        return;
    }
    QReadLocker lock(&m_Computer->lock);
    NvComputer host = *m_Computer;
    lock.unlock();
    QSize size;
    if (enabled && mode == "client") {
        QScreen* screen = m_Window ? QGuiApplication::screenAt(streamWindowGeometry(m_Window).center()) : nullptr;
        if (!screen) screen = QGuiApplication::primaryScreen();
        if (screen) size = screen->size() * screen->devicePixelRatio();
        if (size.isEmpty() || size.width() > 16384 || size.height() > 16384) {
            emit screenApplied(tr("Unsupported client display size for Super Screen."));
            return;
        }
    }
    m_DisplayPending = true;
    auto result = std::make_shared<QString>();
    auto thread = QThread::create([host, config, size, result]() mutable {
        try {
            NvHTTP http(&host);
            http.setSuperScreen(config.query(size).mid(1));
            QSettings().setValue("superScreen/" + host.uuid, config.values());
        }
        catch (const GfeHttpResponseException& e) {
            *result = e.toQString().trimmed();
        }
        catch (const QtNetworkReplyException& e) {
            *result = e.toQString().trimmed();
        }
    });
    connect(thread, &QThread::finished, this, [this, result]() {
        m_DisplayPending = false;
        emit screenApplied(*result);
        if (m_ReconnectAfterDisplay && m_Island && !m_DisconnectOnly) {
            m_ReconnectAfterDisplay = false;
            reconnectCurrent(m_PendingPictureSettings);
        }
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

static QRect islandTravel(const QRect& bounds, const QSize& island)
{
    const int margin = qMin(24, qMin(bounds.width(), bounds.height()) / 8);
    return QRect(bounds.topLeft() + QPoint(margin, margin),
                 QSize(qMax(0, bounds.width() - island.width() - 2 * margin),
                       qMax(0, bounds.height() - island.height() - 2 * margin)));
}

void Session::restoreIslandPosition()
{
    if (!m_Island || !m_Window) return;
    const QRect bounds = streamWindowGeometry(m_Window);
    m_Island->rootObject()->setProperty("streamBounds", bounds);
    const QRect travel = islandTravel(bounds, m_Island->size());
    m_Island->setPosition(travel.topLeft() + QPoint(qRound(travel.width() * m_IslandFraction.x()),
                                                   qRound(travel.height() * m_IslandFraction.y())));
}

void Session::moveIsland(int dx, int dy)
{
    if (!m_Island || !m_Window) return;
    const QRect travel = islandTravel(streamWindowGeometry(m_Window), m_Island->size());
    const QPoint offset = m_Island->position() + QPoint(dx, dy) - travel.topLeft();
    m_Island->setPosition(travel.topLeft() + QPoint(qBound(0, offset.x(), travel.width()),
                                                  qBound(0, offset.y(), travel.height())));
}

void Session::saveIslandPosition()
{
    if (!m_Island || !m_Window) return;
    const QRect travel = islandTravel(streamWindowGeometry(m_Window), m_Island->size());
    const QPoint offset = m_Island->position() - travel.topLeft();
    if (travel.width()) m_IslandFraction.setX(qBound(0.0, double(offset.x()) / travel.width(), 1.0));
    if (travel.height()) m_IslandFraction.setY(qBound(0.0, double(offset.y()) / travel.height(), 1.0));
    QSettings().setValue("island/fraction", m_IslandFraction);
}

void Session::setIslandExpanded(bool expanded)
{
    if (!m_Island || m_IslandExpanded == expanded) return;
    m_IslandExpanded = expanded;
    if (expanded) {
        m_SystemKeysBeforeIsland = m_InputHandler->isSystemKeyCaptureActive();
        m_RestoreCapture = m_InputHandler->isCaptureActive();
        m_InputHandler->raiseAllKeys();
        m_InputHandler->cancelTouchInput();
        m_InputHandler->resetIslandGamepads();
        m_InputHandler->setCaptureActive(false);
        m_Island->requestActivate();
    }
    else {
        SDL_RaiseWindow(m_Window);
        m_InputHandler->setCaptureActive(!m_MiniWindow && m_RestoreCapture);
    }
}

void Session::setInputOptions(bool swapFaces, bool swapMouse, bool reverseScroll)
{
    if (m_ControllerView && m_ControllerView->rootObject())
        m_ControllerView->rootObject()->setProperty("swapFaces", swapFaces);
    m_Preferences->swapFaceButtons = swapFaces;
    m_Preferences->swapMouseButtons = swapMouse;
    m_Preferences->reverseScrollDirection = reverseScroll;
    m_InputHandler->setInputOptions(swapFaces, swapMouse, reverseScroll);
    m_Preferences->save();
}

QVariantMap Session::inputOptions() const
{
    return {{"vibrateFallback", m_Preferences->vibrateFallback},
            {"vibrateFallbackStrength", m_Preferences->vibrateFallbackStrength},
            {"vibrateScreenGamepad", m_Preferences->vibrateScreenGamepad}, {"absoluteMouse", m_InputHandler ? m_InputHandler->absoluteMouseMode() : m_Preferences->absoluteMouseMode}, {"volumeKeys", m_Preferences->volumeKeysToHost}, {"swapFaces", m_Preferences->swapFaceButtons}, {"swapMouse", m_Preferences->swapMouseButtons},
            {"reverseScroll", m_Preferences->reverseScrollDirection}, {"gamepadMouse", m_Preferences->gamepadMouse},
            {"scrollStick", m_Preferences->scrollingStick}, {"sideButtons", m_Preferences->mouseSideButtons}};
}

void Session::setKeyCaptureMode(int mode)
{
    if (!m_InputHandler || mode < StreamingPreferences::CSK_OFF || mode > StreamingPreferences::CSK_ALWAYS) return;
    m_Preferences->captureSysKeysMode = static_cast<StreamingPreferences::CaptureSysKeysMode>(mode);
    m_InputHandler->setSystemKeyCapture(m_Preferences->captureSysKeysMode);
    m_Preferences->save();
}

void Session::setVolumeKeysToHost(bool enabled)
{
    m_InputHandler->raiseAllKeys();
    m_InputHandler->setVolumeKeysToHost(enabled);
    m_Preferences->volumeKeysToHost = enabled;
    m_Preferences->save();
}

bool Session::hasTouchscreen() const
{
    return SystemProperties::hasTouchscreen();
}

#ifdef Q_OS_WIN
static QString windowsScreenKeyboard()
{
    wchar_t directory[MAX_PATH];
    const UINT length = GetSystemDirectoryW(directory, MAX_PATH);
    if (!length || length >= MAX_PATH) return {};
    return QString::fromWCharArray(directory, length) + QStringLiteral("/osk.exe");
}
#endif

bool Session::supportsScreenKeyboard() const
{
#ifdef Q_OS_WIN
    if (QFileInfo::exists(windowsScreenKeyboard())) return true;
#endif
    return SDL_HasScreenKeyboardSupport() == SDL_TRUE;
}

void Session::openScreenKeyboard()
{
    if (!m_Island || !supportsScreenKeyboard()) return;
#ifdef Q_OS_WIN
    if (!SDL_HasScreenKeyboardSupport()) {
        if (QProcess::startDetached(windowsScreenKeyboard(), QStringList{}))
            QMetaObject::invokeMethod(m_Island->rootObject(), "closePanel");
        return;
    }
#endif
    QMetaObject::invokeMethod(m_Island->rootObject(), "closePanel");
    SDL_StartTextInput();
    m_ScreenKeyboardOpen = true;
}

void Session::toggleIslandMouse()
{
    m_Preferences->absoluteMouseMode = !m_InputHandler->absoluteMouseMode();
    m_InputHandler->setAbsoluteMouseMode(m_Preferences->absoluteMouseMode);
    m_Preferences->save();
}

QVariantMap Session::videoSettings() const
{
    const auto screen = SuperScreen::load(m_Computer->uuid);
    const bool fixedFps = hasSuperScreen() && screen.enabled;
    const int nextFps = fixedFps ? screen.hz : m_Preferences->fps;
    int display = m_Window ? SDL_GetWindowDisplayIndex(m_Window) : -1;
    int maxHz = 0;
    QVariantList displaySizes;
    if (display >= 0) {
        const int modes = SDL_GetNumDisplayModes(display);
        for (int i = 0; i < modes; ++i) {
            SDL_DisplayMode mode{};
            if (SDL_GetDisplayMode(display, i, &mode) != 0) continue;
            maxHz = qMax(maxHz, mode.refresh_rate);
            QSize size(mode.w, mode.h);
            if (size.isValid() && !size.isEmpty() && !displaySizes.contains(size)) displaySizes.append(size);
        }
    }
    return {{"displaySizes", displaySizes}, {"unlockFps", m_Preferences->unlockFps}, {"displayHz", maxHz}, {"width", m_Preferences->width}, {"height", m_Preferences->height}, {"fps", nextFps},
            {"globalFps", m_Preferences->fps}, {"refreshChanged", hasSuperScreen() && m_LaunchFps > 0 && nextFps != m_LaunchFps},
            {"unlockBitrate", m_Preferences->unlockBitrate}, {"supportsAudioExit", m_Computer->supportsAudioExit}, {"muteExit", m_Preferences->muteHostOnExit},
            {"hdr", m_Preferences->enableHdr}, {"audio", int(m_Preferences->audioConfig)},
            {"pacing", m_Preferences->pacingMode}, {"hostAudio", m_Preferences->playAudioOnHost},
            {"optimize", m_Preferences->gameOptimizations}, {"bitrate", m_Preferences->bitrateKbps}, {"codec", int(m_Preferences->videoCodecConfig)},
            {"fixedFps", fixedFps}};
}

void Session::reconnectVideo(int width, int height, int fps, int bitrate, int codec, QVariantMap options)
{
    if (width < 1 || width > 16384 || height < 1 || height > 16384 || fps < 1 || fps > 1000 ||
        bitrate < 500 || bitrate > 500000 || (codec != 0 && codec != 1 && codec != 2 && codec != 4)) return;
    m_Preferences->width = width;
    m_Preferences->height = height;
    if (!videoSettings().value("fixedFps").toBool()) {
        m_Preferences->fps = fps;
        m_Preferences->unlockFps = options.value("unlockFps", m_Preferences->unlockFps).toBool();
    }
    m_Preferences->bitrateKbps = bitrate;
    m_Preferences->videoCodecConfig = StreamingPreferences::VideoCodecConfig(codec);
    int audio = options.value("audio", int(m_Preferences->audioConfig)).toInt();
    if (audio >= 0 && audio <= 2) m_Preferences->audioConfig = StreamingPreferences::AudioConfig(audio);
    m_Preferences->enableHdr = options.value("hdr", m_Preferences->enableHdr).toBool();
    m_Preferences->muteHostOnExit = options.value("muteExit", m_Preferences->muteHostOnExit).toBool();
    m_Preferences->pacingMode = qBound(0, options.value("pacing", m_Preferences->pacingMode).toInt(), 3);
    m_Preferences->playAudioOnHost = options.value("hostAudio", m_Preferences->playAudioOnHost).toBool();
    m_Preferences->gameOptimizations = options.value("optimize", m_Preferences->gameOptimizations).toBool();
    m_Preferences->save();
    m_PendingPictureSettings.clear();
    m_ReconnectRequested = true;
    endFromIsland(false);
}

bool Session::stretchVideo() const
{
    return StreamUtils::stretchVideo();
}

void Session::setStretchVideo(bool enabled)
{
    StreamUtils::setStretchVideo(enabled);
    m_Preferences->setProperty("stretchVideo", enabled);
    m_Preferences->save();
    if (m_Window) {
        // Some backends cache the destination rectangle until the decoder is recreated.
        SDL_Event reset{};
        reset.type = SDL_RENDER_DEVICE_RESET;
        SDL_PushEvent(&reset);
    }
}

bool Session::toggleMiniWindow()
{
#if SDL_VERSION_ATLEAST(2, 0, 16)
    if (!m_Window) return false;
    if (!m_MiniWindow) {
        SDL_Rect bounds;
        if (SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(m_Window), &bounds) < 0) return false;
        m_CaptureBeforeMini = m_IslandExpanded ? m_RestoreCapture : m_InputHandler->isCaptureActive();
        m_InputHandler->raiseAllKeys();
        m_InputHandler->cancelTouchInput();
        m_InputHandler->resetIslandGamepads();
        m_InputHandler->setCaptureActive(false);
        m_PreviousWindowFlags = SDL_GetWindowFlags(m_Window);
        auto& rect = m_PreviousWindowRect;
        SDL_GetWindowPosition(m_Window, &rect.x, &rect.y);
        SDL_GetWindowSize(m_Window, &rect.w, &rect.h);
        if (m_PreviousWindowFlags & SDL_WINDOW_FULLSCREEN) toggleFullscreen();
        if (m_PreviousWindowFlags & SDL_WINDOW_MAXIMIZED) SDL_RestoreWindow(m_Window);
        SDL_Rect video{0, 0, m_StreamConfig.width, m_StreamConfig.height};
        SDL_Rect mini{0, 0, bounds.w / 3, bounds.h / 3};
        StreamUtils::scaleSourceToDestinationSurface(&video, &mini, false);
        SDL_SetWindowSize(m_Window, mini.w, mini.h);
        SDL_SetWindowPosition(m_Window, bounds.x + bounds.w - mini.w - 16, bounds.y + bounds.h - mini.h - 16);
        SDL_SetWindowAlwaysOnTop(m_Window, SDL_TRUE);
    } else {
        SDL_SetWindowAlwaysOnTop(m_Window, (m_PreviousWindowFlags & SDL_WINDOW_ALWAYS_ON_TOP) ? SDL_TRUE : SDL_FALSE);
        if (m_PreviousWindowFlags & SDL_WINDOW_FULLSCREEN) {
            toggleFullscreen();
        } else {
            auto& rect = m_PreviousWindowRect;
            SDL_SetWindowPosition(m_Window, rect.x, rect.y);
            SDL_SetWindowSize(m_Window, rect.w, rect.h);
            if (m_PreviousWindowFlags & SDL_WINDOW_MAXIMIZED) SDL_MaximizeWindow(m_Window);
        }
    }
    m_MiniWindow = !m_MiniWindow;
    if (m_ControllerView) m_ControllerView->setVisible(!m_MiniWindow);
    if (!m_MiniWindow) {
        m_RestoreCapture = m_CaptureBeforeMini;
        m_InputHandler->setCaptureActive(!m_IslandExpanded && m_CaptureBeforeMini);
    }
    if (m_Island) {
        m_Island->rootObject()->setProperty("miniWindow", m_MiniWindow);
        if (m_MiniWindow && m_IslandExpanded) {
            QMetaObject::invokeMethod(m_Island->rootObject(), "closePanel");
        }
        m_Island->setVisible(!m_MiniWindow);
        SDL_RaiseWindow(m_Window);
    }
#endif
    return m_MiniWindow;
}

void Session::setMouseControls(bool gamepad, int stick, bool sideButtons)
{
    if (stick < 0 || stick > 2) return;
    m_Preferences->gamepadMouse = gamepad;
    m_Preferences->scrollingStick = stick;
    m_Preferences->mouseSideButtons = sideButtons;
    m_Preferences->save();
    if (m_InputHandler) m_InputHandler->setMouseControls(gamepad, stick, sideButtons);
}

void Session::setLocalVibration(bool fallback, int strength, bool screenGamepad)
{
    m_Preferences->vibrateFallback = fallback;
    m_Preferences->vibrateFallbackStrength = qBound(0, strength, 200);
    m_Preferences->vibrateScreenGamepad = screenGamepad;
    m_Preferences->save();
    if (m_InputHandler) m_InputHandler->updateLocalVibration();
}

void Session::setRumbleStrength(int percent)
{
    percent = qBound(0, percent, 100);
    if (m_InputHandler) m_InputHandler->setRumbleStrength(percent);
    QSettings().setValue("input/rumbleStrength", percent);
}

void Session::setTrackpad(bool enabled)
{
    m_Preferences->absoluteTouchMode = !enabled;
    if (m_InputHandler) m_InputHandler->setTrackpad(enabled);
    m_Preferences->save();
}

void Session::requestRemoteQuit()
{
    if (m_DisconnectOnly || m_RemoteQuitPending.exchange(true)) return;
    m_ReconnectAfterDisplay = false;
    m_RemoteQuitError.clear();
    QReadLocker lock(&m_Computer->lock);
    NvComputer host = *m_Computer;
    lock.unlock();
    const int expected = m_App.id;
    auto error = std::make_shared<QString>();
    auto thread = QThread::create([host, expected, error]() mutable {
        try {
            NvHTTP http(&host);
            http.quitExpectedApp(expected);
        } catch (const GfeHttpResponseException& e) {
            *error = e.toQString();
        } catch (const QtNetworkReplyException& e) {
            *error = e.toQString();
        }
    });
    connect(thread, &QThread::finished, this, [this, error]() {
        if (!m_Island) return;
        if (error->isEmpty()) {
            // The explicit request already stopped the app. Cleanup only disconnects.
            endFromIsland(false);
        } else {
            m_RemoteQuitError = *error;
            m_RemoteQuitPending = false;
            if (m_TerminatedDuringQuit) {
                m_UnexpectedTermination = true;
                emit displayLaunchError(m_RemoteQuitError);
                interrupt();
            } else {
                QMetaObject::invokeMethod(m_Island->rootObject(), "showNotice",
                                          Q_ARG(QVariant, QVariant(m_RemoteQuitError)));
            }
        }
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void Session::endFromIsland(bool quit)
{
    if (quit) {
        requestRemoteQuit();
        return;
    }
    if (m_ReconnectRequested && m_Island && m_Island->rootObject()) {
        m_ReconnectTab = m_Island->rootObject()->property("page").toInt();
    }
    m_ReconnectAfterDisplay = false;
    m_DisconnectOnly = true;
    if (!m_ReconnectRequested && m_Window) emit leavingVideo(streamWindowGeometry(m_Window));
    interrupt();
}

void Session::setTouchController(bool enabled, bool edit)
{
    applyTouchController(enabled, edit);
    QSettings().setValue("controller/enabled", m_ControllerView != nullptr);
}

void Session::applyTouchController(bool enabled, bool edit)
{
#if SDL_VERSION_ATLEAST(2, 0, 14)
    if (!enabled) {
        delete m_ControllerView;
        m_ControllerView = nullptr;
        if (m_VirtualJoystick) {
            if (m_InputHandler) m_InputHandler->setScreenGamepad(-1, false);
            const auto id = SDL_JoystickInstanceID(m_VirtualJoystick);
            SDL_JoystickClose(m_VirtualJoystick);
            m_VirtualJoystick = nullptr;
            for (int i = 0; i < SDL_NumJoysticks(); ++i) {
                if (SDL_JoystickGetDeviceInstanceID(i) == id) {
                    SDL_JoystickDetachVirtual(i);
                    break;
                }
            }
        }
        return;
    }
    if (!m_ControllerView) {
        if (!m_InputHandler || !supportsTouchController()) return;
        int device = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0);
        if (device < 0) return;
        m_VirtualJoystick = SDL_JoystickOpen(device);
        if (!m_VirtualJoystick) { SDL_JoystickDetachVirtual(device); return; }
        m_InputHandler->setScreenGamepad(SDL_JoystickInstanceID(m_VirtualJoystick), compactController());
        // SDL maps the triggers from the full signed joystick range to 0..32767.
        SDL_JoystickSetVirtualAxis(m_VirtualJoystick, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
        SDL_JoystickSetVirtualAxis(m_VirtualJoystick, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
        m_ControllerView = new QQuickView;
        m_ControllerView->setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
        m_ControllerView->setColor(Qt::transparent);
        m_ControllerView->setResizeMode(QQuickView::SizeRootObjectToView);
        m_ControllerView->rootContext()->setContextProperty("stream", this);
        m_ControllerView->setSource(QUrl("qrc:/gui/TouchController.qml"));
        if (!m_ControllerView->rootObject()) { applyTouchController(false, false); return; }
        positionController();
        m_ControllerView->setOpacity(1.0);
        m_ControllerView->show();
    }
    m_ControllerView->rootObject()->setProperty("editing", edit);
    m_ControllerView->rootObject()->setProperty("controlOpacity", controllerOpacity() / 100.0);
    if (edit && m_IslandExpanded) QMetaObject::invokeMethod(m_Island->rootObject(), "closePanel");
    m_InputHandler->setCaptureActive(false);
    if (m_Island) m_Island->raise();
#else
    Q_UNUSED(enabled)
    Q_UNUSED(edit)
#endif
}

void Session::setControllerButtons(bool compact, bool guide)
{
    QSettings settings;
    settings.setValue("controller/compact", compact);
    if (m_VirtualJoystick && m_InputHandler)
        m_InputHandler->setScreenGamepad(SDL_JoystickInstanceID(m_VirtualJoystick), compact);
    settings.setValue("controller/guide", guide);
    if (m_ControllerView && m_ControllerView->rootObject()) {
        m_ControllerView->rootObject()->setProperty("compact", compact);
        m_ControllerView->rootObject()->setProperty("showGuide", guide);
    }
}

void Session::setControllerOpacity(int value)
{
    value = qBound(0, value, 100);
    QSettings().setValue("controller/opacity", value);
    if (m_ControllerView) m_ControllerView->rootObject()->setProperty("controlOpacity", value / 100.0);
}

void Session::positionController()
{
    if (!m_ControllerView || !m_Window) return;
    m_ControllerView->setGeometry(streamWindowGeometry(m_Window));
}

void Session::controllerMask(QVariantList rectangles)
{
    if (!m_ControllerView) return;
    QRegion region;
    for (const auto& rect : rectangles) region |= rect.toRectF().toAlignedRect();
    m_ControllerView->setMask(region);
}

void Session::controllerInput(QString name, bool down, double x, double y)
{
#if SDL_VERSION_ATLEAST(2, 0, 14)
    if (!m_VirtualJoystick || ((m_IslandExpanded || m_MiniWindow) && down)) return;
    if (name == "left" || name == "right") {
        int axis = name == "left" ? SDL_CONTROLLER_AXIS_LEFTX : SDL_CONTROLLER_AXIS_RIGHTX;
        SDL_JoystickSetVirtualAxis(m_VirtualJoystick, axis, qRound(x * 32767));
        SDL_JoystickSetVirtualAxis(m_VirtualJoystick, axis + 1, qRound(y * 32767));
    } else if (name == "lefttrigger" || name == "righttrigger") {
        int axis = name == "lefttrigger" ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
        SDL_JoystickSetVirtualAxis(m_VirtualJoystick, axis, down ? 32767 : -32768);
    } else {
        auto button = SDL_GameControllerGetButtonFromString(name.toLatin1().constData());
        if (button != SDL_CONTROLLER_BUTTON_INVALID) SDL_JoystickSetVirtualButton(m_VirtualJoystick, button, down);
    }
#else
    Q_UNUSED(name)
    Q_UNUSED(down)
    Q_UNUSED(x)
    Q_UNUSED(y)
#endif
}

void Session::createIsland()
{
    if (!WMUtils::isRunningDesktopEnvironment()) return;
    if (!m_StreamClock.isValid()) m_StreamClock.start();
    m_Island = new QQuickView;
    m_Island->setTitle(tr("Moonbeam stream controls"));
    m_Island->setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_Island->setColor(Qt::transparent);
    m_Island->setResizeMode(QQuickView::SizeViewToRootObject);
    m_Island->rootContext()->setContextProperty("stream", this);
    m_Island->setSource(QUrl("qrc:/gui/StreamIsland.qml"));
    if (!m_Island->rootObject()) {
        delete m_Island;
        m_Island = nullptr;
        return;
    }
    QSettings settings;
    if (settings.contains("island/fraction")) {
        m_IslandFraction = settings.value("island/fraction").toPointF();
    } else if (settings.contains("island/position")) {
        m_Island->setPosition(streamWindowGeometry(m_Window).topLeft() + settings.value("island/position").toPoint());
        saveIslandPosition();
    }
    connect(m_Island, &QWindow::widthChanged, this, &Session::restoreIslandPosition);
    connect(m_Island, &QWindow::heightChanged, this, &Session::restoreIslandPosition);
    restoreIslandPosition();
    m_Island->show();
    if (controllerEnabled()) applyTouchController(true, false);
    if (m_ReopenControls) {
        m_Island->rootObject()->setProperty("page", m_ReconnectTab);
        QMetaObject::invokeMethod(m_Island->rootObject(), "showReconnected",
                                  Q_ARG(QVariant, QVariant(m_PendingPictureSettings)));
    }
    else {
        SDL_RaiseWindow(m_Window);
    }
}

bool Session::handleIslandEvent(const SDL_Event& event)
{
    if (!m_Island) return false;
    if (m_MiniWindow) {
        if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT && event.button.clicks == 2) toggleMiniWindow();
        return (event.type >= SDL_KEYDOWN && event.type <= SDL_MOUSEWHEEL) ||
               (event.type >= SDL_FINGERDOWN && event.type <= SDL_FINGERMOTION) ||
               event.type == SDL_CONTROLLERBUTTONDOWN || event.type == SDL_CONTROLLERBUTTONUP ||
               event.type == SDL_CONTROLLERAXISMOTION
#if SDL_VERSION_ATLEAST(2, 0, 14)
               || event.type == SDL_SENSORUPDATE || (event.type >= SDL_CONTROLLERTOUCHPADDOWN && event.type <= SDL_CONTROLLERSENSORUPDATE)
#endif
               ;
    }
    if (m_ScreenKeyboardOpen) {
        if (event.type == SDL_TEXTINPUT) {
            LiSendUtf8TextEvent(event.text.text, qstrlen(event.text.text));
            return true;
        }
        if (!SDL_IsScreenKeyboardShown(m_Window) ||
            (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE)) {
            SDL_StopTextInput();
            m_ScreenKeyboardOpen = false;
            if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE) return true;
        } else if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
            return event.key.keysym.sym != SDLK_BACKSPACE && event.key.keysym.sym != SDLK_RETURN;
        }
    }
    if (m_ControllerView && m_ControllerView->rootObject()->property("editing").toBool()) {
        const char* action = nullptr;
        if (event.type == SDL_CONTROLLERBUTTONDOWN) {
            switch (event.cbutton.button) {
            case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: action = "previous"; break;
            case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: action = "next"; break;
            case SDL_CONTROLLER_BUTTON_A: action = "mode"; break;
            case SDL_CONTROLLER_BUTTON_B: action = "cancel"; break;
            case SDL_CONTROLLER_BUTTON_X: action = "undo"; break;
            case SDL_CONTROLLER_BUTTON_START: action = "save"; break;
            case SDL_CONTROLLER_BUTTON_DPAD_UP: action = "up"; break;
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN: action = "down"; break;
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT: action = "left"; break;
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: action = "right"; break;
            }
        }
        if (event.type == SDL_KEYDOWN) {
            switch (event.key.keysym.sym) {
            case SDLK_LEFT: action = "left"; break;
            case SDLK_RIGHT: action = "right"; break;
            case SDLK_UP: action = "up"; break;
            case SDLK_DOWN: action = "down"; break;
            case SDLK_TAB: action = (event.key.keysym.mod & KMOD_SHIFT) ? "previous" : "next"; break;
            case SDLK_ESCAPE: action = "cancel"; break;
            case SDLK_SPACE: action = "mode"; break;
            case SDLK_RETURN: action = "save"; break;
            case SDLK_z: if (event.key.keysym.mod & (KMOD_CTRL | KMOD_GUI)) action = "undo"; break;
            }
        }
        if (action) QMetaObject::invokeMethod(m_ControllerView->rootObject(), "navigate", Q_ARG(QVariant, QString::fromLatin1(action)));
        // Editing captures stream input, including key releases and touchpad events.
        return (event.type >= SDL_KEYDOWN && event.type <= SDL_MOUSEWHEEL) ||
               (event.type >= SDL_FINGERDOWN && event.type <= SDL_FINGERMOTION) ||
               event.type == SDL_CONTROLLERBUTTONDOWN || event.type == SDL_CONTROLLERBUTTONUP ||
               event.type == SDL_CONTROLLERAXISMOTION
#if SDL_VERSION_ATLEAST(2, 0, 14)
               || event.type == SDL_SENSORUPDATE || (event.type >= SDL_CONTROLLERTOUCHPADDOWN && event.type <= SDL_CONTROLLERSENSORUPDATE)
#endif
               ;
    }
    auto root = m_Island->rootObject();
    const bool keyboardChord = event.type == SDL_KEYDOWN && !event.key.repeat &&
        (m_Preferences->islandF8 ? event.key.keysym.sym == SDLK_F8 :
         event.key.keysym.sym == SDLK_m && (event.key.keysym.mod & KMOD_CTRL) &&
         (event.key.keysym.mod & KMOD_ALT) && (event.key.keysym.mod & KMOD_SHIFT));
    bool gamepadChord = false;
    if (event.type == SDL_CONTROLLERBUTTONDOWN) {
        auto pad = SDL_GameControllerFromInstanceID(event.cbutton.which);
        auto trigger = m_Preferences->islandStart ? SDL_CONTROLLER_BUTTON_START : SDL_CONTROLLER_BUTTON_BACK;
        bool chordButton = event.cbutton.button == trigger || event.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER ||
                           event.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
        gamepadChord = pad && chordButton && SDL_GameControllerGetButton(pad, trigger) &&
            SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) &&
            SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    }
    if (keyboardChord || gamepadChord) {
        QMetaObject::invokeMethod(root, "toggle");
        return true;
    }
    if (!m_IslandExpanded) return false;
    if (event.type == SDL_CONTROLLERAXISMOTION &&
        (event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX || event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY)) {
        QMetaObject::invokeMethod(root, "moveStick", Q_ARG(QVariant, event.caxis.which),
                                  Q_ARG(QVariant, event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX),
                                  Q_ARG(QVariant, int(event.caxis.value)));
    } else if (event.type == SDL_CONTROLLERDEVICEREMOVED) {
        QMetaObject::invokeMethod(root, "releaseStick", Q_ARG(QVariant, event.cdevice.which));
    }
    if (event.type == SDL_CONTROLLERBUTTONDOWN) {
        const char* action = nullptr;
        switch (event.cbutton.button) {
        case SDL_CONTROLLER_BUTTON_A: {
            QKeyEvent press(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
            QKeyEvent release(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier);
            QCoreApplication::sendEvent(m_Island, &press);
            QCoreApplication::sendEvent(m_Island, &release);
            break;
        }
        case SDL_CONTROLLER_BUTTON_B: action = "back"; break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: action = "previous"; break;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: action = "next"; break;
        case SDL_CONTROLLER_BUTTON_DPAD_UP: action = "up"; break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: action = "down"; break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: action = "left"; break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: action = "right"; break;
        }
        if (action) QMetaObject::invokeMethod(root, "navigate", Q_ARG(QVariant, QString::fromLatin1(action)));
    }
    // Close on release so the entire tap is consumed by the overlay.
    if ((event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT) ||
        event.type == SDL_FINGERUP)
        QMetaObject::invokeMethod(root, "closePanel");
    return (event.type >= SDL_KEYDOWN && event.type <= SDL_MOUSEWHEEL) ||
           (event.type >= SDL_FINGERDOWN && event.type <= SDL_FINGERMOTION) ||
           event.type == SDL_CONTROLLERBUTTONDOWN || event.type == SDL_CONTROLLERBUTTONUP ||
           event.type == SDL_CONTROLLERAXISMOTION
#if SDL_VERSION_ATLEAST(2, 0, 14)
           || event.type == SDL_SENSORUPDATE || (event.type >= SDL_CONTROLLERTOUCHPADDOWN && event.type <= SDL_CONTROLLERSENSORUPDATE)
#endif
           ;
}
