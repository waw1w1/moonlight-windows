#include "session.h"
#include <QPainter>
#include <QSettings>
#include <chrono>

#ifdef Q_OS_WIN
namespace {
constexpr int IslandWidth = 392;
constexpr int IslandHeader = 52;
constexpr int IslandRowHeight = 48;
enum Row { FrameRate, Bitrate, Reconnect, DesktopSize, ApplyDesktop, Statistics, Return, Disconnect, Quit, RowCount };
}

bool Session::islandRowVisible(int row) const
{
    if (row == DesktopSize || row == ApplyDesktop) return m_SupportsSuper && m_SuperEnabled;
    if (row == Reconnect) return m_DraftFps != m_StreamConfig.fps || m_DraftBitrate != m_StreamConfig.bitrate;
    return true;
}

void Session::pollIsland()
{
    if (m_IslandTransition.isValid() && m_IslandTransition.elapsed() - m_LastAnimationFrame >= 16) drawIsland();
    if (!m_IslandOpen && m_IslandIdle.isValid() && m_IslandIdle.elapsed() >= 3500 && !m_OrbDimmed) {
        m_OrbDimmed = true;
        drawIsland();
    }
    if (m_DisplayUpdate.valid() && m_DisplayUpdate.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        m_IslandMessage = m_DisplayUpdate.get();
        QSettings settings;
        settings.beginGroup("superScreen/" + m_Computer->uuid);
        m_SuperMode = settings.value("mode", m_SuperMode).toString();
        m_DesktopSize = settings.value("size", m_DesktopSize).toSize();
        drawIsland();
    }
    if (m_QuitTimer.isValid() && m_QuitTimer.elapsed() >= 4000) {
        m_QuitTimer.invalidate();
        drawIsland();
    }
}

void Session::updateLiveDesktop()
{
    if (m_DisplayUpdate.valid()) return;
    const auto address = m_Computer->activeAddress;
    const auto port = m_Computer->activeHttpsPort;
    const auto cert = m_Computer->serverCert;
    const auto uuid = m_Computer->uuid;
    const int app = m_App.id;
    const int hz = m_DraftFps;
    const QSize size = m_DraftDesktopSize;
    const QString mode = size == m_DesktopSize ? m_SuperMode : QStringLiteral("custom");
    m_IslandMessage = tr("Applying desktop settings…");
    m_DisplayUpdate = std::async(std::launch::async, [=]() -> QString {
        try {
            NvHTTP http(address, port, cert, true);
            const auto info = http.openConnectionToString(http.m_BaseUrlHttps, "serverinfo", {}, 3000);
            NvHTTP::verifyResponseStatus(info);
            if (NvHTTP::getXmlString(info, "uniqueid") != uuid || NvHTTP::getXmlString(info, "PairStatus") != "1" ||
                    NvHTTP::getCurrentGame(info) != app || NvHTTP::getXmlString(info, "SunshineSuperScreenVersion") != "1")
                return tr("Host or session changed");
            const auto query = QString("sunshineSuperScreen=1&superScreenMode=%1&superScreenWidth=%2&superScreenHeight=%3&superScreenHz=%4")
                    .arg(mode).arg(size.width()).arg(size.height()).arg(hz);
            const auto response = http.openConnectionToString(http.m_BaseUrlHttps, "superscreen", query, 5000);
            NvHTTP::verifyResponseStatus(response);
            QSettings settings;
            settings.beginGroup("superScreen/" + uuid);
            settings.setValue("mode", mode);
            settings.setValue("size", size);
            settings.setValue("hz", hz);
            return tr("Desktop updated · Video stream unchanged");
        } catch (const GfeHttpResponseException& e) { return e.toQString(); }
          catch (const QtNetworkReplyException& e) { return e.toQString(); }
    });
}

void Session::snapshotIslandInputs()
{
    m_HeldKeys.clear();
    int count;
    const Uint8* keys = SDL_GetKeyboardState(&count);
    for (int i = 0; i < count; ++i) if (keys[i]) m_HeldKeys.insert(i);
    m_HeldMouse = SDL_GetMouseState(nullptr, nullptr);
    m_HeldPadButtons.clear();
    m_HeldAxes.clear();
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        const int id = SDL_JoystickGetDeviceInstanceID(i);
        auto* pad = SDL_GameControllerFromInstanceID(id);
        if (!pad) continue;
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b)
            if (SDL_GameControllerGetButton(pad, SDL_GameControllerButton(b))) m_HeldPadButtons.insert({id,b});
        for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; ++a)
            if (qAbs(int(SDL_GameControllerGetAxis(pad, SDL_GameControllerAxis(a)))) > 4096) m_HeldAxes.insert({id,a});
    }
}

bool Session::consumeHeldInput(const SDL_Event& e)
{
    if ((e.type == SDL_KEYUP || e.type == SDL_KEYDOWN) && m_HeldKeys.contains(e.key.keysym.scancode)) {
        if (e.type == SDL_KEYUP) m_HeldKeys.remove(e.key.keysym.scancode);
        return true;
    }
    if ((e.type == SDL_MOUSEBUTTONUP || e.type == SDL_MOUSEBUTTONDOWN) && (m_HeldMouse & SDL_BUTTON(e.button.button))) {
        if (e.type == SDL_MOUSEBUTTONUP) m_HeldMouse &= ~SDL_BUTTON(e.button.button);
        return true;
    }
    if (e.type == SDL_CONTROLLERBUTTONUP || e.type == SDL_CONTROLLERBUTTONDOWN) {
        const QPair<int,int> key(e.cbutton.which, e.cbutton.button);
        if (!m_HeldPadButtons.contains(key)) return false;
        if (e.type == SDL_CONTROLLERBUTTONUP) m_HeldPadButtons.remove(key);
        return true;
    }
    if (e.type == SDL_CONTROLLERAXISMOTION) {
        const QPair<int,int> key(e.caxis.which, e.caxis.axis);
        if (!m_HeldAxes.contains(key)) return false;
        if (qAbs(int(e.caxis.value)) <= 4096) m_HeldAxes.remove(key);
        return true;
    }
    return false;
}

void Session::animateIsland(bool open)
{
    m_TransitionFrom = m_Expansion;
    m_IslandOpen = open;
    m_LastAnimationFrame = 0;
    m_IslandTransition.start();
    m_IslandIdle.start();
    m_OrbDimmed = false;
}

void Session::drawIsland()
{
    int rows = 0;
    for (int row = 0; row < RowCount; ++row) if (islandRowVisible(row)) ++rows;
    if (!m_IslandIdle.isValid()) m_IslandIdle.start();
    const float end = m_IslandOpen ? 1.0f : 0.0f;
    if (m_IslandTransition.isValid()) {
        m_LastAnimationFrame = m_IslandTransition.elapsed();
        const float t = qMin(1.0f, float(m_IslandTransition.elapsed()) / 170.0f);
        m_Expansion = m_TransitionFrom + (end - m_TransitionFrom) * t * t * (3 - 2 * t);
        if (t >= 1.0f) m_IslandTransition.invalidate();
    } else m_Expansion = end;
    int windowWidth, windowHeight;
    SDL_GetWindowSize(m_Window, &windowWidth, &windowHeight);
    const int width = qRound(56 + m_Expansion * (IslandWidth - 56));
    const int height = qRound(56 + m_Expansion * (IslandHeader + IslandRowHeight * rows + 12 - 56));
    m_IslandOrigin.setX(qBound(0, m_IslandOrigin.x(), qMax(0, windowWidth - width)));
    m_IslandOrigin.setY(qBound(0, m_IslandOrigin.y(), qMax(0, windowHeight - height)));
    auto* surface = SDL_CreateRGBSurfaceWithFormat(0, width + 1, height + 1,
                                                   32, SDL_PIXELFORMAT_ARGB8888);
    if (!surface) return;
    QImage image(static_cast<uchar*>(surface->pixels), surface->w, surface->h, surface->pitch, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    if (m_OrbDimmed) painter.setOpacity(0.42);
    const QRect panel(0, 0, width, height);
    QLinearGradient glass(panel.topLeft(), panel.bottomRight());
    glass.setColorAt(0, QColor(58, 88, 113, 216));
    glass.setColorAt(1, QColor(21, 42, 65, 205));
    painter.setPen(QColor(225, 247, 255, 210));
    painter.setBrush(glass);
    painter.drawRoundedRect(panel, 28, 28);
    painter.setPen(Qt::white);
    QFont font;
    font.setPixelSize(18);
    painter.setFont(font);
    if (m_Expansion < 0.7f) {
        painter.drawText(panel, Qt::AlignCenter, QStringLiteral("•••"));
    } else {
        painter.drawText(QRect(0, 0, width, IslandHeader), Qt::AlignCenter, m_IslandMessage.isEmpty() ? tr("Stream controls") : m_IslandMessage);
        const QStringList labels = {
            tr("Target FPS    ‹    %1    ›").arg(m_DraftFps),
            tr("Bitrate    ‹    %1 Mbps    ›").arg(m_DraftBitrate / 1000.0),
            tr("Apply and reconnect"),
            tr("Desktop    ‹    %1 × %2    ›").arg(m_DraftDesktopSize.width()).arg(m_DraftDesktopSize.height()),
            tr("Apply desktop now · %1 Hz").arg(m_DraftFps),
            tr("Performance statistics"),
            tr("Return to stream"),
            tr("Disconnect and keep application running"),
            m_QuitTimer.isValid() ? tr("Press again to quit · Unsaved work may be lost") : tr("Quit host application")
        };
        int visibleRow = 0;
        for (int i = 0; i < labels.size(); ++i) {
            if (!islandRowVisible(i)) continue;
            QRect row(12, IslandHeader + visibleRow++ * IslandRowHeight, width - 24, IslandRowHeight - 3);
            painter.setBrush(i == m_IslandRow ? QColor(132, 210, 230, 110) : QColor(255, 255, 255, 18));
            painter.setPen(i == m_IslandRow ? QColor(Qt::white) : QColor(Qt::transparent));
            painter.drawRoundedRect(row, 16, 16);
            painter.setPen(Qt::white);
            painter.drawText(row, Qt::AlignCenter, labels[i]);
        }
    }
    painter.end();
    m_OverlayManager.setIslandSurface(surface, m_IslandOrigin);
}

bool Session::handleIslandEvent(const SDL_Event& e)
{
    if (e.type == SDL_QUIT && !m_UnexpectedTermination && (m_Preferences->quitAppAfter || m_ExitOnQuitConfirmation) &&
            !m_ShouldExit && !m_Cancelled && !m_ConfirmQuit && !m_KeepHostApp && !reconnectRequested()) {
        if (!m_IslandOpen) {
            m_PreviousCapture = m_InputHandler->isCaptureActive();
            m_InputHandler->releaseIslandInputs();
            m_InputHandler->setCaptureActive(false);
            animateIsland(true);
            m_DraftFps = m_StreamConfig.fps;
            m_DraftBitrate = m_StreamConfig.bitrate;
            m_DraftDesktopSize = m_DesktopSize;
        }
        m_IslandRow = Quit;
        m_QuitTimer.start();
        drawIsland();
        return true;
    }
    const int IslandLeft = m_IslandOrigin.x();
    const int IslandTop = m_IslandOrigin.y();
    bool key = e.type == SDL_KEYDOWN && !e.key.repeat;
    bool button = e.type == SDL_CONTROLLERBUTTONDOWN;
    bool click = e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT;
    SDL_Keycode action = key ? e.key.keysym.sym : SDLK_UNKNOWN;
    bool toggle = key && action == SDLK_m && (e.key.keysym.mod & KMOD_CTRL) &&
            (e.key.keysym.mod & KMOD_ALT) && (e.key.keysym.mod & KMOD_SHIFT);
    if (button) {
        auto* pad = SDL_GameControllerFromInstanceID(e.cbutton.which);
        const auto pressed = [&](SDL_GameControllerButton b) { return pad && SDL_GameControllerGetButton(pad, b); };
        toggle = (e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER ||
                  e.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER || e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK) && pressed(SDL_CONTROLLER_BUTTON_LEFTSHOULDER) && pressed(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) &&
                pressed(SDL_CONTROLLER_BUTTON_BACK);
        switch (e.cbutton.button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP: action = SDLK_UP; break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: action = SDLK_DOWN; break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: action = SDLK_LEFT; break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: action = SDLK_RIGHT; break;
        case SDL_CONTROLLER_BUTTON_A: action = SDLK_RETURN; break;
        case SDL_CONTROLLER_BUTTON_B: action = SDLK_ESCAPE; break;
        }
    }
    if (m_QuitTimer.isValid() && m_QuitTimer.elapsed() >= 4000) {
        m_QuitTimer.invalidate();
        drawIsland();
    }
    if (click && SDL_GetRelativeMouseMode() == SDL_FALSE &&
            QRect(m_IslandOrigin, m_IslandOpen ? QSize(IslandWidth, IslandHeader) : QSize(56,56)).contains(e.button.x, e.button.y)) {
        m_IslandDragging = true;
        m_DragMoved = false;
        m_DragStart = QPoint(e.button.x, e.button.y);
        m_DragOrigin = m_IslandOrigin;
        m_OrbDimmed = false;
        m_IslandIdle.restart();
        return true;
    }
    if (m_IslandDragging && e.type == SDL_MOUSEMOTION) {
        const QPoint delta = QPoint(e.motion.x, e.motion.y) - m_DragStart;
        if (delta.manhattanLength() > 4) m_DragMoved = true;
        if (m_DragMoved) { m_IslandOrigin = m_DragOrigin + delta; drawIsland(); }
        return true;
    }
    if (m_IslandDragging && e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        m_IslandDragging = false;
        if (m_DragMoved) QSettings().setValue("controlIslandPosition", m_IslandOrigin);
        if (m_DragMoved || m_IslandOpen) return true;
        toggle = true;
    }
    if (!m_IslandOpen) {
        if (consumeHeldInput(e)) return true;
        bool orb = click && QRect(IslandLeft, IslandTop, 56, 56).contains(e.button.x, e.button.y) &&
                SDL_GetRelativeMouseMode() == SDL_FALSE;
        if (!toggle && !orb) return false;
        m_PreviousCapture = m_InputHandler->isCaptureActive();
        m_InputHandler->releaseIslandInputs();
        m_InputHandler->setCaptureActive(false);
        animateIsland(true);
        m_DraftBitrate = m_StreamConfig.bitrate;
        m_DraftDesktopSize = m_DesktopSize;
        m_NavAxes.clear();
        if (m_AudioExitUnavailable) m_IslandMessage = tr("Exit mute unavailable on this host");
        m_IslandRow = 0;
        m_DraftFps = m_StreamConfig.fps;
        drawIsland();
        return true;
    }
    if (e.type == SDL_CONTROLLERAXISMOTION && e.caxis.axis <= SDL_CONTROLLER_AXIS_LEFTY) {
        const QPair<int,int> axis(e.caxis.which, e.caxis.axis);
        if (qAbs(int(e.caxis.value)) < 8192) m_NavAxes.remove(axis);
        if (qAbs(int(e.caxis.value)) > 20000 && !m_NavAxes.contains(axis)) {
            m_NavAxes.insert(axis);
            if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) action = e.caxis.value < 0 ? SDLK_UP : SDLK_DOWN;
            else action = e.caxis.value < 0 ? SDLK_LEFT : SDLK_RIGHT;
        }
    }
    if (click) {
        const int y = e.button.y - IslandTop - IslandHeader;
        if (e.button.x < IslandLeft || e.button.x >= IslandLeft + IslandWidth || e.button.y < IslandTop)
            action = SDLK_ESCAPE;
        else if (y >= 0) {
            int index = y / IslandRowHeight;
            action = SDLK_ESCAPE;
            for (int row = 0; row < RowCount; ++row) {
                if (!islandRowVisible(row) || index-- != 0) continue;
                m_IslandRow = row;
                action = row == FrameRate || row == Bitrate || row == DesktopSize ?
                        (e.button.x < IslandLeft + IslandWidth / 2 ? SDLK_LEFT : SDLK_RIGHT) : SDLK_RETURN;
                break;
            }
        }
    }
    if (toggle || action == SDLK_ESCAPE || (action == SDLK_RETURN && m_IslandRow == Return)) {
        m_ExitOnQuitConfirmation = false;
        snapshotIslandInputs();
        animateIsland(false);
        m_InputHandler->setCaptureActive(m_PreviousCapture);
    } else if (action == SDLK_UP || action == SDLK_DOWN) {
        do {
            m_IslandRow = (m_IslandRow + (action == SDLK_UP ? RowCount - 1 : 1)) % RowCount;
        } while (!islandRowVisible(m_IslandRow));
    } else if (m_IslandRow == Bitrate && (action == SDLK_LEFT || action == SDLK_RIGHT)) {
        m_DraftBitrate = qBound(500, m_DraftBitrate + (action == SDLK_RIGHT ? 1000 : -1000), 500000);
    } else if (m_IslandRow == DesktopSize && (action == SDLK_LEFT || action == SDLK_RIGHT)) {
        QList<QSize> sizes = {QSize(1280,720), QSize(1920,1080), QSize(2560,1440), QSize(3840,2160)};
        if (!sizes.contains(m_DesktopSize)) sizes.append(m_DesktopSize);
        const int index = sizes.indexOf(m_DraftDesktopSize);
        m_DraftDesktopSize = sizes.at((index + (action == SDLK_RIGHT ? 1 : int(sizes.size()) - 1)) % sizes.size());
    } else if (m_IslandRow == FrameRate && (action == SDLK_LEFT || action == SDLK_RIGHT)) {
        const int rates[] = {24, 30, 45, 60, 75, 90, 120, 144, 165, 240, 360, 480, 1000};
        if (action == SDLK_RIGHT) {
            for (int rate : rates) if (rate > m_DraftFps) { m_DraftFps = rate; break; }
        } else {
            for (int i = SDL_arraysize(rates) - 1; i >= 0; --i)
                if (rates[i] < m_DraftFps) { m_DraftFps = rates[i]; break; }
        }
    } else if (action == SDLK_RETURN) {
        if (m_IslandRow == Reconnect && !m_DisplayUpdate.valid()) {
            m_ReconnectFps = m_DraftFps;
            interrupt();
        } else if (m_IslandRow == Statistics) {
            m_OverlayManager.setOverlayState(Overlay::OverlayDebug, !m_OverlayManager.isOverlayEnabled(Overlay::OverlayDebug));
        } else if (m_IslandRow == ApplyDesktop) {
            updateLiveDesktop();
        } else if (m_IslandRow == Disconnect && !m_DisplayUpdate.valid()) {
            m_KeepHostApp = true;
            interrupt();
        } else if (m_IslandRow == Quit && !m_DisplayUpdate.valid()) {
            if (m_QuitTimer.isValid()) {
                m_ShouldExit = m_ExitOnQuitConfirmation;
                m_ConfirmQuit = true;
                interrupt();
            } else m_QuitTimer.start();
        }
    }
    if (!m_IslandOpen || m_IslandRow != Quit) m_QuitTimer.invalidate();
    if (action != SDLK_UNKNOWN || click || toggle) drawIsland();
    return (e.type >= SDL_KEYDOWN && e.type <= SDL_MOUSEWHEEL) ||
           e.type == SDL_CONTROLLERAXISMOTION || e.type == SDL_CONTROLLERBUTTONUP || button ||
           (e.type >= SDL_FINGERDOWN && e.type <= SDL_FINGERMOTION) ||
           (e.type >= SDL_CONTROLLERTOUCHPADDOWN && e.type <= SDL_CONTROLLERSENSORUPDATE);
}
#endif
