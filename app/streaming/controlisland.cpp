#include "session.h"
#include "streamutils.h"
#include <QPainter>
#include <QPainterPath>
#include <QPicture>
#include <QLocale>
#include <QEasingCurve>
#include <cmath>
#include <QSettings>
#include <QProcess>
#include <QDir>
#include <chrono>

#ifdef Q_OS_WIN
#include "../../moonlight-common-c/sunbeam/extensions.h"
#include "input/devicevibration.h"
#include "input/windowspen.h"
#include "input/xboxusb.h"
#include <SDL_syswm.h>
namespace
{
enum Action {
    Tabs,
    Pin,
    PinTraffic,
    Microphone,
    EditPicture,
    Resolution,
    FrameRate,
    Bitrate,
    Codec,
    Hdr,
    Audio,
    Pacing,
    HostAudio,
    Optimize,
    ExitMute,
    Reconnect,
    ApplyDesktop,
    MouseMode,
    TouchMode,
    SwapMouse,
    SwapFace,
    GamepadMouse,
    Restart,
    Disconnect,
    Quit,
    SuperMode,
    DesktopWidth,
    DesktopHeight,
    DesktopHz,
    ScreenPad, PadOpacity, PadLayout, SuperToggle, SideButtons, Stretch, CompactWindow, Keyboard, ScrollStick, Vibration,
    SystemAudioEffects, TouchVibration, FallbackVibration, FallbackStrength, UnlockFps, VolumeKeys,
    FirstOption
};
const QColor Ink(242, 248, 255), Secondary(220, 232, 243), RowFill(255, 255, 255, 19);
const QColor Healthy(120, 210, 176), Warning(255, 208, 142), Danger(255, 161, 151);
constexpr int Header = 80;
constexpr int PanelWidth = 392;

QString number(double value, int digits = 1)
{
    return value < 0 || !std::isfinite(value) ? QStringLiteral("—") : QLocale().toString(value, 'f', digits);
}

QString receiveRate(double mbps)
{
    return number(mbps, mbps < 1 ? 3 : 2) + QStringLiteral(" Mbps");
}

void glass(QPainter& p, QRectF box, qreal radius, QColor tint, bool focused = false)
{
    p.save();
    p.setPen(Qt::NoPen);
    for (int spread = 4; spread >= 1; --spread) {
        p.setBrush(QColor(8, 18, 32, 3));
        p.drawRoundedRect(box.adjusted(-spread, 2 - spread, spread, 2 + spread), radius + spread, radius + spread);
    }
    p.restore();
    box.adjust(.6, .6, -.6, -.6);
    p.setPen(Qt::NoPen);
    p.setBrush(tint);
    p.drawRoundedRect(box, radius, radius);
    QLinearGradient sheen(box.topLeft(), box.bottomLeft());
    sheen.setColorAt(0, QColor(255, 255, 255, 36));
    sheen.setColorAt(.28, Qt::transparent);
    sheen.setColorAt(.76, Qt::transparent);
    sheen.setColorAt(1, QColor(99, 174, 210, 20));
    QLinearGradient rim(box.topLeft(), box.bottomRight());
    rim.setColorAt(0, QColor(255, 255, 255, 220));
    rim.setColorAt(.45, QColor(230, 245, 255, 70));
    rim.setColorAt(1, QColor(255, 255, 255, 140));
    p.setBrush(sheen);
    p.setPen(focused ? QPen(Qt::white, 2) : QPen(QBrush(rim), .8));
    p.drawRoundedRect(box, radius, radius);
}

QFont islandFont(int size, bool strong)
{
    QFont f;
    f.setPixelSize(size);
    f.setWeight(strong ? QFont::DemiBold : QFont::Normal);
    return f;
}

void label(QPainter& p, QRectF r, const QString& value, int size = 14, bool strong = false,
    int align = Qt::AlignLeft | Qt::AlignVCenter, QColor color = Ink)
{
    p.setFont(islandFont(size, strong));
    const auto shown = QFontMetricsF(p.font()).elidedText(value, Qt::ElideRight, qMax(0.0, r.width()));
    p.setPen(QColor(8, 16, 26, 225));
    p.drawText(r.translated(0, 1.15), align, shown);
    p.setPen(color);
    p.drawText(r, align, shown);
}

SDL_Surface* toSurface(const QImage& image)
{
    auto* out = SDL_CreateRGBSurfaceWithFormat(0, image.width(), image.height(), 32, SDL_PIXELFORMAT_ARGB8888);
    if (out) {
        for (int y = 0; y < image.height(); ++y)
            memcpy(static_cast<uchar*>(out->pixels) + y * out->pitch, image.constScanLine(y), image.width() * 4);
    }
    return out;
}

QString dimensions(QSize size)
{
    return QStringLiteral("%1 × %2").arg(size.width()).arg(size.height());
}
}

void Session::applyLivePreference(const char* key, bool value)
{
    auto* shared = m_SharedPreferences ? m_SharedPreferences : m_Preferences;
    shared->saveIslandChanges({ { QString::fromLatin1(key), value } });
    if (m_Preferences != shared)
        m_Preferences->setProperty(key, value);
}

void Session::addLatencyTotals(const VIDEO_STATS& stats)
{
    m_FinalStats.decodedFrames += stats.decodedFrames;
    m_FinalStats.renderedFrames += stats.renderedFrames;
    m_FinalStats.totalDecodeTimeUs += stats.totalDecodeTimeUs;
    m_FinalStats.totalPacerTimeUs += stats.totalPacerTimeUs;
    m_FinalStats.totalRenderTimeUs += stats.totalRenderTimeUs;
}

QString Session::latencySummary() const
{
    if (!m_Preferences->showLatencySummary || !m_FinalStats.decodedFrames || !m_FinalStats.renderedFrames) return {};
    double decode = m_FinalStats.totalDecodeTimeUs / (1000. * m_FinalStats.decodedFrames);
    double display = (m_FinalStats.totalPacerTimeUs + m_FinalStats.totalRenderTimeUs) / (1000. * m_FinalStats.renderedFrames);
    QString codec = m_ActiveVideoFormat & VIDEO_FORMAT_MASK_AV1 ? "AV1" :
                    m_ActiveVideoFormat & VIDEO_FORMAT_MASK_H265 ? "HEVC" : "H.264";
    if (m_ActiveVideoFormat & VIDEO_FORMAT_MASK_10BIT) codec += " 10-bit";
    return tr("Client latency %1 ms · Decode %2 ms [%3]").arg(number(decode + display), number(decode), codec);
}

void Session::togglePinnedStats()
{
    m_Pinned = !m_Pinned;
    applyLivePreference("showPerformanceOverlay", m_Pinned);
    drawPinnedStats();
    if (m_IslandOpen)
        drawIsland();
}

void Session::drawConnectionCover(double opacity)
{
    if (opacity <= 0) {
        m_OverlayManager.setGraphicSurface(Overlay::OverlayStreamCover, nullptr);
        m_ConnectionCover = {};
        m_CoverFade.invalidate();
        return;
    }
    // The renderer scales this small copy of the QML background. Video pixels stay on the GPU.
    QImage image = m_ConnectionCover;
    const QRgb alpha = QRgb(qRound(255 * opacity)) << 24;
    for (int y = 0; y < image.height(); ++y) {
        auto* pixels = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x)
            pixels[x] = (pixels[x] & 0xffffff) | alpha;
    }
    if (auto* surface = toSurface(image))
        m_OverlayManager.setGraphicSurface(Overlay::OverlayStreamCover, surface);
}

void Session::drawMouseModeStatus()
{
    if (m_Compact || m_MouseEmulationRefCount == 0) {
        m_OverlayManager.setGraphicSurface(Overlay::OverlayStatusUpdate, nullptr);
        return;
    }
    const QString value = tr("Gamepad mouse mode · Hold Start to turn off");
    const int width = qCeil(QFontMetricsF(islandFont(14, true)).horizontalAdvance(value)) + 32;
    QImage image(qCeil((width + 32) * m_IslandScale), qCeil(60 * m_IslandScale), QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.scale(m_IslandScale, m_IslandScale);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF box(16, 4, width, 40);
    glass(p, box, 20, QColor(16, 24, 37, 76));
    label(p, box, value, 14, true, Qt::AlignCenter);
    p.end();
    if (auto* surface = toSurface(image))
        m_OverlayManager.setGraphicSurface(Overlay::OverlayStatusUpdate, surface);
}

void Session::drawPinnedStats()
{
    if (!m_IslandReady)
        return;
    if (m_Compact || !m_Pinned || !m_Sample.timeMs) {
        if (m_OverlayManager.isOverlayEnabled(Overlay::OverlayDebug))
            m_OverlayManager.setGraphicSurface(Overlay::OverlayDebug, nullptr);
        return;
    }
    QStringList lines{tr("%1 FPS · %2 ms · Dropped %3%")
                      .arg(number(m_Sample.rendered, 0), number(m_Sample.networkMs, 0), number(m_Sample.loss))};
    if (m_Sample.localUpdates >= 0)
        lines << tr("Local updates  %1/s").arg(number(m_Sample.localUpdates, 0));
    if (m_PinTraffic) lines << tr("Received  %1").arg(receiveRate(m_Sample.receiveMbps));
    QFontMetricsF metrics(islandFont(14, true));
    int width = 0;
    for (const auto& line : lines) width = qMax(width, qCeil(metrics.horizontalAdvance(line)) + 30);
    const int height = 16 + 20 * lines.size();
    QImage image(qCeil((width + 17) * m_IslandScale), qCeil((height + 17) * m_IslandScale), QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.scale(m_IslandScale, m_IslandScale);
    p.setRenderHint(QPainter::Antialiasing);
    glass(p, QRectF(16, 16, width, height), 18, QColor(16, 22, 32, 24));
    for (int i = 0; i < lines.size(); ++i)
        label(p, QRectF(30, 24 + 20 * i, width - 28, 20), lines[i], 14, true);
    p.end();
    if (auto* surface = toSurface(image))
        m_OverlayManager.setGraphicSurface(Overlay::OverlayDebug, surface);
}

void Session::refreshIslandSample()
{
    // The reporter advances during video silence too. Redrawing an overlay
    // never counts as another video frame.
    const auto window = MoonbeamLatestSample();
    auto sample = m_OverlayManager.latestSample();
#ifdef HAVE_LOCAL_UPDATES
    sample.localUpdates = m_LocalUpdates.rate();
#endif
    if (window.durationMs) {
        sample.timeMs = window.endMs;
        const double scale = 1000. / window.durationMs;
        sample.received = window.received * scale;
        sample.rendered = window.rendered * scale;
        sample.receiveMbps = window.bytes * .008 / window.durationMs;
        const auto total = window.received + window.lost;
        sample.loss = total ? window.lost * 100. / total : 0.;
        if (window.haveRtt) {
            sample.networkMs = window.rtt;
            sample.jitterMs = window.jitter;
        }
        if (window.decoded) sample.decodeMs = window.decodeUs / (1000. * window.decoded);
        if (window.hostSamples) sample.hostMs = window.hostTenths / (10. * window.hostSamples);
    }
    const bool updated = sample.timeMs && sample.timeMs != m_Sample.timeMs;
    if (updated) {
        m_Sample = sample;
        while (!m_History.isEmpty() && sample.timeMs - m_History.first().first >= 60000)
            m_History.removeFirst();
        m_History.append({ sample.timeMs, sample.intervalMs() });
        if (m_Pinned)
            drawPinnedStats();
    }
    StreamAlert alert = StreamAlert::None;
    if (m_PoorConnection.load() || sample.loss > 1 || sample.jitterMs > 10)
        alert = StreamAlert::Network;
    else if (sample.timeMs) {
        if (sample.decodeMs > 10 || sample.received - sample.rendered > 10)
            alert = StreamAlert::Decode;
        else if (sample.hostMs > 12 || (sample.localUpdates < 0 && sample.received < m_ActiveVideoFrameRate * .85))
            alert = StreamAlert::Host;
    }
    const bool changed = alert != m_Alert;
    m_Alert = alert;
    if (changed) {
        m_OrbDimmed = false;
        m_IslandIdle.restart();
    }
    if (changed || (updated && (m_IslandOpen || (m_Preferences->connectionWarnings && alert != StreamAlert::None))))
        drawIsland();
}

void Session::pollIsland()
{
    if (m_Microphone.enabled()) {
        const auto before = m_Microphone.state();
        if (m_Compact || SDL_GetKeyboardFocus() != m_Window) m_Microphone.stop();
        else m_Microphone.poll();
        if (before != m_Microphone.state()) drawIsland();
    }
    XboxUsb::refresh();
    m_TouchGamepad.pollNavigation(m_LastWindowSize, SDL_GetTicks());
    if (m_TouchGamepad.editing() && m_TouchGamepad.dirty) drawTouchGamepad();
    if (m_KeyboardOpened.isValid() && m_KeyboardOpened.elapsed() >= (m_KeyboardSeen ? 400 : 2500)) {
        if (FindWindowW(L"OSKMainClass", nullptr)) {
            m_KeyboardSeen = true;
            m_KeyboardOpened.restart();
        } else stopStreamTextInput();
    }
    if (!m_IslandReady)
        return;
    const auto now = m_SessionTime.elapsed();
    if (m_CoverFade.isValid() && now - m_LastAnimationFrame >= 15) {
        double t = qMin(1., m_CoverFade.elapsed() / 700.);
        drawConnectionCover((1 - t) * (1 - t) * (1 - t));
        m_LastAnimationFrame = now;
        if (!m_CoverFade.isValid())
            drawIsland();
    }
    if (now - m_LastSamplePoll >= 100) {
        m_LastSamplePoll = now;
        refreshIslandSample();
    }
    if ((m_MotionActive || m_IslandTransition.isValid() || m_PageTransition.isValid())
        && m_SessionTime.elapsed() - m_LastAnimationFrame >= 15)
        drawIsland();
    if (!m_IslandOpen && !m_IslandDragging && (!m_Preferences->connectionWarnings || m_Alert == StreamAlert::None)
        && m_IslandIdle.elapsed() >= 3500 && !m_OrbDimmed) {
        m_OrbDimmed = true;
        drawIsland();
    }
    if (m_DisplayUpdate.valid() && m_DisplayUpdate.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const auto result = m_DisplayUpdate.get();
        m_IslandMessage = result.second;
        QSettings settings;
        settings.beginGroup("superScreen/" + m_Computer->uuid);
        m_SuperMode = settings.value("mode", m_SuperMode).toString();
        m_DesktopSize = settings.value("size", m_DesktopSize).toSize();
        if (result.first) {
            m_SuperEnabled = settings.value("enabled").toBool();
            m_DesktopHz = settings.value("hz", m_DraftDesktopHz).toInt();
            m_DraftFps = m_SuperEnabled ? m_DesktopHz : m_Preferences->fps;
        }
        drawIsland();
    }
    if (m_QuitTimer.isValid() && m_QuitTimer.elapsed() >= 4000) {
        m_QuitTimer.invalidate();
        drawIsland();
    }
}

void Session::updateLiveDesktop(bool enabled)
{
    if (m_DisplayUpdate.valid())
        return;
    const auto address = m_Computer->activeAddress;
    const auto port = m_Computer->activeHttpsPort;
    const auto cert = m_Computer->serverCert;
    const auto uuid = m_Computer->uuid;
    const int app = m_App.id;
    const int hz = m_DraftDesktopHz;
    const QString mode = m_DraftSuperMode;
    const QSize size = mode == "client" ? m_ClientSize : m_DraftDesktopSize;
    m_IslandMessage = tr("Applying desktop settings…");
    m_DisplayUpdate = std::async(std::launch::async, [=]() -> std::pair<bool, QString> {
        try {
            NvHTTP http(address, port, cert, true);
            const auto info = http.openConnectionToString(http.m_BaseUrlHttps, "serverinfo", {}, 3000);
            NvHTTP::verifyResponseStatus(info);
            if (NvHTTP::getXmlString(info, "uniqueid") != uuid || NvHTTP::getXmlString(info, "PairStatus") != "1"
                || NvHTTP::getCurrentGame(info) != app
                || NvHTTP::getXmlString(info, "SunshineSuperScreenVersion") != "1")
                return { false, tr("Host or session changed") };
            const auto query = enabled ? QString(
                "sunshineSuperScreen=1&superScreenMode=%1&superScreenWidth=%2&superScreenHeight=%3&superScreenHz=%4")
                                   .arg(mode)
                                   .arg(size.width())
                                   .arg(size.height())
                                   .arg(hz) : QStringLiteral("sunshineSuperScreen=0");
            const auto response = http.openConnectionToString(http.m_BaseUrlHttps, "superscreen", query, 5000);
            NvHTTP::verifyResponseStatus(response);
            QSettings settings;
            settings.beginGroup("superScreen/" + uuid);
            settings.setValue("enabled", enabled);
            settings.setValue("mode", mode);
            settings.setValue("size", size);
            settings.setValue("hz", hz);
            return { true, tr("Desktop updated · Video stream unchanged") };
        } catch (const GfeHttpResponseException& e) {
            return { false, e.toQString() };
        } catch (const QtNetworkReplyException& e) {
            return { false, e.toQString() };
        }
    });
}

void Session::snapshotIslandInputs()
{
    m_HeldKeys.clear();
    int count;
    const Uint8* keys = SDL_GetKeyboardState(&count);
    for (int i = 0; i < count; ++i)
        if (keys[i])
            m_HeldKeys.insert(i);
    m_HeldMouse = SDL_GetMouseState(nullptr, nullptr);
    m_HeldPadButtons.clear();
    m_HeldAxes.clear();
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        const int id = SDL_JoystickGetDeviceInstanceID(i);
        auto* pad = SDL_GameControllerFromInstanceID(id);
        if (!pad)
            continue;
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b)
            if (SDL_GameControllerGetButton(pad, SDL_GameControllerButton(b)))
                m_HeldPadButtons.insert({ id, b });
        for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; ++a)
            if (qAbs(int(SDL_GameControllerGetAxis(pad, SDL_GameControllerAxis(a)))) > 4096)
                m_HeldAxes.insert({ id, a });
    }
}

bool Session::consumeHeldInput(const SDL_Event& e)
{
    if ((e.type == SDL_KEYUP || e.type == SDL_KEYDOWN) && m_HeldKeys.contains(e.key.keysym.scancode)) {
        if (e.type == SDL_KEYUP)
            m_HeldKeys.remove(e.key.keysym.scancode);
        return true;
    }
    if ((e.type == SDL_MOUSEBUTTONUP || e.type == SDL_MOUSEBUTTONDOWN) && (m_HeldMouse & SDL_BUTTON(e.button.button))) {
        if (e.type == SDL_MOUSEBUTTONUP)
            m_HeldMouse &= ~SDL_BUTTON(e.button.button);
        return true;
    }
    if (e.type == SDL_CONTROLLERBUTTONUP || e.type == SDL_CONTROLLERBUTTONDOWN) {
        const QPair<int, int> key(e.cbutton.which, e.cbutton.button);
        if (!m_HeldPadButtons.contains(key))
            return false;
        if (e.type == SDL_CONTROLLERBUTTONUP)
            m_HeldPadButtons.remove(key);
        return true;
    }
    if (e.type == SDL_CONTROLLERAXISMOTION) {
        const QPair<int, int> key(e.caxis.which, e.caxis.axis);
        if (!m_HeldAxes.contains(key))
            return false;
        if (qAbs(int(e.caxis.value)) <= 4096)
            m_HeldAxes.remove(key);
        return true;
    }
    return false;
}

void Session::setIslandOpen(bool open)
{
    if (open == m_IslandOpen)
        return;
    if (open && m_CoverFade.isValid())
        drawConnectionCover(0);
    if (open) {
        stopStreamTextInput();
        if (m_PenInput) m_PenInput->cancel();
        m_TouchGamepad.release();
        m_PreviousCapture = m_InputHandler->isCaptureActive();
        m_InputHandler->releaseIslandInputs();
        m_InputHandler->setCaptureActive(false);
        m_DraftFps = m_StreamConfig.fps;
        m_DraftBitrate = m_StreamConfig.bitrate;
        m_DraftDesktopSize = m_DesktopSize;
        m_DraftSuperMode = m_SuperMode;
        m_DraftDesktopHz = m_DesktopHz;
        m_NumberField = -1;
        m_ExpandedChoice = m_VisibleChoices = -1;
        m_PictureChanges.clear();
        refreshDisplayFrameRates();
        m_NavAxes.clear();
        m_IslandMessage = m_AudioExitUnavailable ? tr("Exit mute unavailable on this host") : QString();
        m_Page = IslandPage::Status;
        m_EditingPicture = false;
        m_Scroll = 0;
        m_IslandRow = Tabs;
    } else {
        snapshotIslandInputs();
        m_InputHandler->setCaptureActive(m_PreviousCapture);
        m_ExitOnQuitConfirmation = false;
        m_QuitTimer.invalidate();
    }
    m_TransitionFrom = m_Expansion;
    m_DragSlider = -1;
    m_IslandOpen = open;
    m_InputHandler->suspendDeviceMotion(open || m_Compact || m_TouchGamepad.editing());
    m_TouchGamepad.dirty = true;
    drawTouchGamepad();
    m_IslandTransition.start();
    m_IslandIdle.start();
    m_OrbDimmed = false;
    drawIsland();
}

void Session::changeIslandPage(int index)
{
    index = (index + 4) % 4;
    m_OutgoingPage = m_CurrentPagePicture;
    m_OutgoingScroll = m_Scroll;
    m_PageDirection = index >= int(m_Page) ? 1 : -1;
    m_Page = IslandPage(index);
    m_IslandRow = Tabs;
    m_Scroll = 0;
    m_EditingPicture = false;
    m_ExpandedChoice = m_VisibleChoices = -1;
    m_DragSlider = -1;
    m_NumberField = -1;
    m_IslandMessage.clear();
    m_QuitTimer.invalidate();
    m_PageTransition.start();
    drawIsland();
}

void Session::setIslandAnchor(QPoint pos)
{
    const int margin = qMin(qRound(24 * m_IslandScale), qMin(m_LastWindowSize.width(), m_LastWindowSize.height()) / 8);
    const int xRange = m_LastWindowSize.width() - 2 * margin - m_IslandExtent.width();
    const int yRange = m_LastWindowSize.height() - 2 * margin - m_IslandExtent.height();
    if (xRange > 0)
        m_IslandAnchor.setX(qBound(0., (pos.x() - margin) / double(xRange), 1.));
    if (yRange > 0)
        m_IslandAnchor.setY(qBound(0., (pos.y() - margin) / double(yRange), 1.));
}

QPicture Session::paintIslandPage(qreal inner, qreal dt, qreal& contentHeight)
{
    const bool alerted = m_Alert != StreamAlert::None && m_Preferences->connectionWarnings;
    const QColor statusColor = m_Alert == StreamAlert::Network ? Danger
        : m_Alert != StreamAlert::None                         ? Warning
                                                               : Healthy;
    const QString host = tr("Host"), network = tr("Network"), decoder = tr("Decoder");
    const auto pref = [&](const char* key) { return m_PictureChanges.value(key, m_Preferences->property(key)); };
    const QStringList codecs { tr("Automatic"), "H.264", "HEVC", "HEVC", "AV1" };

    const QSize resolution(pref("width").toInt(), pref("height").toInt());
    const auto codecName = codecs.value(pref("videoCodecConfig").toInt(), codecs.first());
    const int left = Qt::AlignLeft | Qt::AlignVCenter, right = Qt::AlignRight | Qt::AlignVCenter;

    QPicture body;
    QPainter b(&body);
    b.setRenderHint(QPainter::Antialiasing);
    qreal y = 0;
    m_Hits.clear();
    const auto heading = [&](const QString& name) {
        label(b, { 8, y, inner - 16, 30 }, name, 15, true);
        y += 32;
    };
    const auto metric = [&](const QString& name, const QString& value) {
        label(b, { 8, y, inner * .42 - 8, 23 }, name, 14, false, left, Secondary);
        label(b, { inner * .40, y, inner * .60 - 8, 23 }, value, 14, true, right);
        y += 25;
    };
    const auto sliderRow = [&](int id, const QString& title, const QString& amount, int value, int minimum, int maximum) {
        QRectF slider(0, y, inner, 62);
        m_Hits.append({ id, slider });
        glass(b, slider, 18, RowFill);
        label(b, { 14, y + 3, inner / 2, 27 }, title, 15, true);
        label(
            b, { inner / 2, y + 3, inner / 2 - 14, 27 }, amount, 14, true, right);
        const qreal knob = 19 + (inner - 38) * qBound(0., (value - minimum) / double(maximum - minimum), 1.);
        glass(b, { 18, y + 38, inner - 36, 9 }, 4.5, QColor(255, 255, 255, 40));
        glass(b, { 18, y + 38, qMax(2., knob - 18), 9 }, 4.5, QColor(123, 211, 231, 135));
        glass(b, { knob - 9, y + 33, 18, 19 }, 9, QColor(229, 246, 255, 200));
        y += 68;
    };
    const auto button = [&](int id, const QString& name, const QString& value = {}, int checked = -1) {
        QRectF bounds(0, y, inner, 50);
        m_Hits.append({ id, bounds });
        glass(b, bounds, 18, id == Quit ? QColor(160, 53, 45, 50) : RowFill);
        qreal trail = 0;
        if (checked >= 0) {
            QRectF track(inner - 66, y + 10, 52, 30);
            glass(b, track, 15, checked ? QColor(107, 203, 175, 110) : QColor(22, 35, 51, 60));
            b.setBrush(Ink);
            b.setPen(Qt::NoPen);
            const double pos = m_SwitchPositions[id].advance(checked, 215, .72, dt, m_ReducedMotion, m_MotionActive);
            b.drawEllipse(QRectF(track.x() + 3 + 22 * pos, track.y() + 3, 24, 24));
            trail = 68;
        } else if (!value.isEmpty()) {
            trail = qMin(inner * .54, QFontMetricsF(islandFont(15, true)).horizontalAdvance(value) + 16);
            label(b, { inner - trail - 12, y, trail, 50 }, value, 15, true, right);
        }
        label(b, { 14, y, inner - trail - 28, 50 }, name, 15, true, left, id == Quit ? Danger : Ink);
        y += 56;
    };
    const auto choice = [&](int id, const QString& name) {
        const auto current = islandChoiceValue(id);
        const bool expanded = m_ExpandedChoice == id;
        button(id, name, islandChoiceLabel(id, current) + (expanded ? "   ⌄" : "   ›"));
        if (m_VisibleChoices == id) {
            const auto values = islandChoices(id);
            const double reveal = qBound(
                0., m_ChoiceReveal.advance(expanded ? 1. : 0., 260, .72, dt, m_ReducedMotion, m_MotionActive), 1.);
            const double start = y, extent = values.size() * 49 * reveal;
            b.save();
            b.setClipRect(QRectF(0, y, inner, extent));
            b.setOpacity(reveal);
            for (int i = 0; i < values.size(); ++i) {
                QRectF bounds(10, y, inner - 10, 46);
                if (expanded && bounds.center().y() < start + extent)
                    m_Hits.append({ FirstOption + i, bounds });
                glass(b, bounds, 16, RowFill);
                label(b, bounds.adjusted(14, 0, -38, 0), islandChoiceLabel(id, values[i]), 14);
                if (values[i] == current)
                    label(b, bounds.adjusted(0, 0, -14, 0), QStringLiteral("✓"), 16, true, right);
                y += 49;
            }
            b.restore();
            y = start + extent;
        }
    };
    if (m_IslandOpen || m_Expansion > .01) {
        if (m_Page == IslandPage::Status) {
            QString title, detail;
            switch (m_Alert) {
            case StreamAlert::Network:
                title = tr("Network is causing stutter");
                detail = tr("Round trip %1 ms · Jitter %2 ms · Dropped %3%")
                             .arg(number(m_Sample.networkMs), number(m_Sample.jitterMs), number(m_Sample.loss));
                break;
            case StreamAlert::Decode:
                title = tr("Decoder is falling behind");
                detail = tr("Decode %1 ms · Rendering %2 FPS")
                             .arg(number(m_Sample.decodeMs), number(m_Sample.rendered, 0));
                break;
            case StreamAlert::Host:
                title = tr("Host is producing frames slowly");
                detail = tr("Host processing %1 ms · Received %2 FPS")
                             .arg(number(m_Sample.hostMs), number(m_Sample.received, 0));
                break;
            default:
                title = m_Sample.timeMs ? tr("Smooth") : tr("Waiting for stream readings");
                detail = m_Sample.timeMs ? tr("No bottleneck in the current readings.")
                                         : tr("Readings appear when the stream is running.");
                break;
            }
            b.setPen(Qt::NoPen);
            b.setBrush(m_Sample.timeMs || alerted ? statusColor : Secondary);
            b.drawEllipse(QRectF(8, 12, 12, 12));
            label(b, { 30, 0, inner - 38, 29 }, title, 22, true);
            label(b, { 30, 29, inner - 38, 22 }, detail, 13, false, left, Secondary);
            y = 60;
            if (MoonbeamCanUseMicrophone()) {
                QString mic = tr("Share microphone");
                switch (m_Microphone.state()) {
                case StreamMicrophone::State::Connecting: mic = tr("Microphone · Connecting…"); break;
                case StreamMicrophone::State::Recording: mic = tr("Microphone · Sharing"); break;
                case StreamMicrophone::State::Timeout: mic = tr("Microphone · Host timed out"); break;
                case StreamMicrophone::State::NoCable: mic = tr("Install VB-CABLE on the host"); break;
                case StreamMicrophone::State::DeviceError: mic = tr("Check microphone access"); break;
                case StreamMicrophone::State::Off: break;
                }
                button(Microphone, mic, {}, m_Microphone.enabled());
            } else {
                metric(tr("Microphone"), tr("Requires encrypted Sunbeam"));
            }
            const QStringList names { host, network, decoder };
            const double readings[] { m_Sample.hostMs, m_Sample.networkMs, m_Sample.decodeMs };
            const StreamAlert alerts[] { StreamAlert::Host, StreamAlert::Network, StreamAlert::Decode };
            qreal cell = (inner - 32) / 3;
            for (int i = 0; i < 3; ++i) {
                qreal x = i * (cell + 16);
                glass(b, { x, y, cell, 64 }, 16,
                    m_Alert == alerts[i] ? QColor(statusColor.red(), statusColor.green(), statusColor.blue(), 65)
                                         : RowFill);
                label(b, { x + 10, y + 5, cell - 20, 20 }, names[i], 13, false, left, Secondary);
                label(b, { x + 10, y + 24, cell - 15, 32 }, number(readings[i]) + QStringLiteral(" ms"), 20, true);
                if (i < 2)
                    label(b, { x + cell, y, 16, 64 }, QStringLiteral("›"), 17, true, Qt::AlignCenter);
            }
            y += 76;
            glass(b, { 0, y, inner, 109 }, 18, RowFill);
            label(b, { 12, y + 4, inner - 100, 24 }, tr("Frame interval · Last 60 seconds"), 13, true);
            label(b, { inner - 89, y + 4, 77, 24 }, number(m_Sample.intervalMs()) + " ms", 13, false, right);
            QRectF chart(12, y + 31, inner - 24, 67);
            const double budget = m_ActiveVideoFrameRate > 0 ? 1000. / m_ActiveVideoFrameRate : 0.;
            double ceiling = qMax(1., 3 * budget);
            for (const auto& item : m_History)
                ceiling = qMax(ceiling, item.second);
            auto cy = [&](double v) { return chart.bottom() - v / ceiling * chart.height(); };
            b.setPen(QPen(QColor(230, 240, 250, 100), 1, Qt::DashLine));
            if (budget > 0)
                b.drawLine(QPointF(chart.left(), cy(budget)), QPointF(chart.right(), cy(budget)));
            QPainterPath path;
            bool previous = false;
            b.setBrush(Qt::NoBrush);
            b.setPen(QPen(m_Alert == StreamAlert::None ? Ink : statusColor, 2));
            quint64 lastTime = 0;
            for (const auto& item : m_History) {
                const auto age = m_Sample.timeMs - item.first;
                if (item.second <= 0 || age >= 60000) {
                    previous = false;
                    continue;
                }
                QPointF point(chart.right() - chart.width() * age / 60000., cy(item.second));
                if (previous && item.first - lastTime < 2500)
                    path.lineTo(point);
                else {
                    path.moveTo(point);
                    b.drawPoint(point);
                }
                previous = true;
                lastTime = item.first;
            }
            b.drawPath(path);
            y += 118;
            metric(tr("Frame rate"),
                tr("Received %1 · Rendered %2").arg(number(m_Sample.received, 0), number(m_Sample.rendered, 0)));
            if (m_Sample.localUpdates >= 0)
                metric(tr("Local updates"), tr("%1/s").arg(number(m_Sample.localUpdates, 0)));
            metric(tr("Dropped frames"), number(m_Sample.loss) + "%");
            metric(tr("Picture"),
                m_Sample.size.isValid() ? dimensions(m_Sample.size) + " · " + m_Sample.decoder : QStringLiteral("—"));
            metric(tr("Configured bitrate"), number(m_StreamConfig.bitrate / 1000.) + " Mbps");
            y += 4;
            metric(tr("Receive rate"), receiveRate(m_Sample.receiveMbps));
            button(Pin, tr("Pin readings in the screen corner"), {}, m_Pinned);
            if (m_Pinned) button(PinTraffic, tr("Include receive rate"), {}, m_PinTraffic);
        } else if (m_Page == IslandPage::Picture && !m_EditingPicture) {
            metric(tr("Resolution"), dimensions(resolution));
            metric(tr("Target frame rate"), QString::number(m_DraftFps) + " FPS");
            metric(tr("Bitrate"), number(m_DraftBitrate / 1000.) + " Mbps");
            metric(tr("Video codec"), codecName);
            y += 6;
            button(EditPicture, tr("Adjust picture settings"), QStringLiteral("›"));
        } else if (m_Page == IslandPage::Picture) {
            heading(tr("Applies immediately"));
            button(Stretch, tr("Stretch video to fill window"), {}, m_Preferences->stretchVideo);
            if (m_SupportsSuper)
                button(SuperToggle, tr("Super Screen"), {}, m_SuperEnabled);
            if (m_SupportsSuper && m_SuperEnabled) {
                choice(SuperMode, tr("Desktop mode"));
                const auto numeric = [&](int id, const QString& name, int value) {
                    button(id, name, m_NumberField == id ? m_NumberText + QStringLiteral("│") : QString::number(value));
                };
                if (m_DraftSuperMode == "custom") {
                    numeric(DesktopWidth, tr("Desktop width"), m_DraftDesktopSize.width());
                    numeric(DesktopHeight, tr("Desktop height"), m_DraftDesktopSize.height());
                }
                numeric(DesktopHz, tr("Refresh rate (Hz)"), m_DraftDesktopHz);
                if (m_DraftSuperMode != m_SuperMode || m_DraftDesktopSize != m_DesktopSize
                    || m_DraftDesktopHz != m_DesktopHz)
                    button(ApplyDesktop, tr("Apply desktop now · %1 Hz").arg(m_DraftDesktopHz));
            }
            heading(tr("Applies after reconnecting"));
            choice(Resolution, tr("Resolution"));
            if (!m_SuperEnabled) {
                button(UnlockFps, tr("Unlock additional frame rates"), {}, pref("unlockFrameRates").toBool());
                choice(FrameRate, tr("Target frame rate"));
            } else
                metric(tr("Target frame rate"), QString::number(m_DraftFps) + " FPS");
            sliderRow(Bitrate, tr("Bitrate"), number(m_DraftBitrate / 1000.) + " Mbps", m_DraftBitrate, 500,
                      m_Preferences->unlockBitrate ? 500000 : qMax(150000, m_StreamConfig.bitrate));
            choice(Codec, tr("Video codec"));
            choice(Pacing, tr("Frame pacing"));
            button(Hdr, QStringLiteral("HDR"), {}, pref("enableHdr").toBool());
            choice(Audio, tr("Audio channels"));
            button(SystemAudioEffects, tr("Allow system audio effects"), {}, pref("allowSystemAudioEffects").toBool());
            button(Optimize, tr("Optimize host game settings"), {}, pref("gameOptimizations").toBool());
            button(HostAudio, tr("Play audio on host"), {}, pref("playAudioOnHost").toBool());
            if (m_SupportsExitMute)
                button(ExitMute, tr("Mute host audio on exit"), {}, pref("muteHostAudioOnExit").toBool());
            if (m_DraftFps != m_StreamConfig.fps || m_DraftBitrate != m_StreamConfig.bitrate
                || !m_PictureChanges.isEmpty())
                button(Reconnect, tr("Apply and reconnect"));
        } else if (m_Page == IslandPage::Input) {
            button(VolumeKeys, tr("Send keyboard volume keys to the host"), {}, m_Preferences->volumeKeysToHost);
            button(Keyboard, tr("On-screen keyboard"));
            heading(tr("Mouse"));
            button(SideButtons, tr("Forward mouse side buttons"), {}, m_Preferences->mouseSideButtons);
            button(MouseMode, tr("Remote desktop mouse mode"), {}, m_InputHandler->absoluteMouseMode());
            button(SwapMouse, tr("Swap mouse buttons"), {}, m_Preferences->swapMouseButtons);
            if (SDL_GetNumTouchDevices() > 0)
                button(TouchMode, tr("Direct touch"), {}, m_Preferences->absoluteTouchMode);
            heading(tr("Gamepad"));
            button(ScreenPad, tr("On-screen gamepad"), {}, m_TouchGamepad.enabled());
            if (m_TouchGamepad.enabled()) {
                const int opacity = m_DragSlider == PadOpacity ? m_SliderPreview : m_TouchGamepad.opacity;
                sliderRow(PadOpacity, tr("Opacity"), QString::number(opacity) + "%", opacity, 0, 100);
                button(PadLayout, tr("Edit gamepad layout"));
            }
            if (DeviceVibration::available()) {
                if (m_TouchGamepad.enabled() && !m_Preferences->onlyStickButtons)
                    button(TouchVibration, tr("Game vibration on the on-screen gamepad"), {}, m_Preferences->touchGamepadVibration);
                button(FallbackVibration, tr("Vibrate this device when the gamepad cannot"), {}, m_Preferences->deviceVibrationFallback);
                if (m_Preferences->deviceVibrationFallback) {
                    const int strength = m_DragSlider == FallbackStrength ? m_SliderPreview : m_Preferences->deviceVibrationStrength;
                    sliderRow(FallbackStrength, tr("Device vibration strength"), QString::number(strength) + "%", strength, 0, 200);
                }
            }
            button(SwapFace, tr("Swap A/B and X/Y"), {}, m_Preferences->swapFaceButtons);
            button(ScrollStick, tr("Analog stick scrolling"), QStringList{tr("Off"), tr("Right stick"), tr("Left stick")}.at(m_Preferences->scrollStick));
            button(Vibration, tr("Gamepad vibration strength"), QString::number(m_Preferences->rumbleStrength) + "%");
            button(GamepadMouse, tr("Gamepad mouse emulation"), {}, m_Preferences->gamepadMouse);
        } else {
            heading(m_App.name);
            const qint64 seconds = m_SessionTime.elapsed() / 1000;
            label(b, { 8, y, inner - 16, 24 },
                QStringLiteral("%1 · %2:%3")
                    .arg(m_Computer->name)
                    .arg(seconds / 60)
                    .arg(seconds % 60, 2, 10, QChar('0')),
                14, false, left, Secondary);
            y += 34;
            button(CompactWindow, tr("Picture in picture"), {}, m_Compact);
            button(Restart, tr("Reconnect"));
            button(Disconnect, tr("Disconnect and keep application running"));
            button(Quit,
                m_QuitTimer.isValid() ? tr("Press again to quit · Unsaved work may be lost")
                                      : tr("Quit host application"));
        }
        if (!m_IslandMessage.isEmpty()) {
            label(b, { 8, y, inner - 16, 40 }, m_IslandMessage, 14, true, left, Warning);
            y += 40;
        }
    }
    b.end();
    contentHeight = qMax(0., y - 4);
    return body;
}

void Session::toggleStreamKeyboard()
{
    if (HWND keyboard = FindWindowW(L"OSKMainClass", nullptr)) {
        stopStreamTextInput();
        PostMessageW(keyboard, WM_CLOSE, 0, 0);
        return;
    }
    m_InputHandler->setCaptureActive(false);
    if (!QProcess::startDetached(QDir(qEnvironmentVariable("SystemRoot")).filePath(QStringLiteral("System32/osk.exe")), QStringList{})) {
        setIslandOpen(true);
        changeIslandPage(int(IslandPage::Input));
        m_IslandMessage = tr("Could not open the Windows on-screen keyboard.");
    } else {
        m_KeyboardOpened.start();
        m_KeyboardSeen = false;
        m_InputHandler->raiseAllKeys();
        SDL_StartTextInput();
    }
}

void Session::stopStreamTextInput()
{
    if (!m_KeyboardOpened.isValid()) return;
    SDL_StopTextInput();
    m_KeyboardOpened.invalidate();
    m_ImeComposing = m_KeyboardSeen = false;
}

bool Session::handleStreamTextInput(const SDL_Event& event)
{
    if (event.type == SDL_KEYUP && m_TextKeys.remove(event.key.keysym.scancode)) return true;
#if SDL_VERSION_ATLEAST(2, 0, 22)
    if (event.type == SDL_TEXTEDITING_EXT) {
        if (m_KeyboardOpened.isValid()) m_ImeComposing = event.editExt.text && event.editExt.text[0];
        SDL_free(event.editExt.text);
        return true;
    }
#endif
    if (!m_KeyboardOpened.isValid()) return false;
    if (event.type == SDL_TEXTEDITING) {
        m_ImeComposing = event.edit.text[0] != 0;
        return true;
    }
    if (event.type == SDL_TEXTINPUT) {
        m_ImeComposing = false;
        if (m_IslandReady && !m_Compact && !m_IslandOpen && !m_TouchGamepad.editing() &&
            SDL_GetKeyboardFocus() == m_Window && event.text.text[0])
            LiSendUtf8TextEvent(event.text.text, unsigned(SDL_strlen(event.text.text)));
        return true;
    }
    if (event.type != SDL_KEYDOWN) return false;
    const auto sym = event.key.keysym.sym;
    const auto mod = event.key.keysym.mod;
    const bool shortcut = (mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)) &&
                          !(mod & KMOD_MODE) && !((mod & KMOD_RALT) && (mod & KMOD_LCTRL));
    if (m_ImeComposing || (!shortcut && ((sym >= SDLK_SPACE && sym < SDLK_DELETE) ||
        (sym >= 0xa0 && sym < SDLK_SCANCODE_MASK) || (sym >= SDLK_KP_1 && sym <= SDLK_KP_PERIOD)))) {
        m_TextKeys.insert(event.key.keysym.scancode);
        return true;
    }
    return false;
}

void Session::refreshDisplayFrameRates()
{
    QString device;
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof(monitor);
    if (SDL_GetWindowWMInfo(m_Window, &info) &&
        GetMonitorInfoW(MonitorFromWindow(info.info.win.window, MONITOR_DEFAULTTONEAREST), &monitor))
        device = QString::fromWCharArray(monitor.szDevice);
    m_DisplayFrameRates = m_Preferences->frameRateChoices(device, m_PictureChanges.value("unlockFrameRates", m_Preferences->unlockFrameRates).toBool());
}

void Session::enterCompactAfterFocusLoss()
{
    // Wait for the foreground handoff before distinguishing an app switch
    // from a transient loss of focus during a window-mode change.
    if (!m_CompactFocusLoss.isValid() || m_CompactFocusLoss.elapsed() < 120) return;
    HWND foreground = GetForegroundWindow();
    if (!foreground && m_CompactFocusLoss.elapsed() < 1000) return;
    m_CompactFocusLoss.invalidate();
    if (!foreground || m_Compact || !m_IslandReady || reconnectRequested() ||
        m_Cancelled.load() || m_TouchGamepad.editing()) return;
    DWORD process = 0;
    GetWindowThreadProcessId(foreground, &process);
    if (!process || process == GetCurrentProcessId()) return;
    wchar_t className[128]{};
    GetClassNameW(foreground, className, 128);
    if (!_wcsicmp(className, L"OSKMainClass") || !_wcsicmp(className, L"IPTip_Main_Window")) return;

    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(m_Window, &info)) return;
    if (IsIconic(info.info.win.window)) ShowWindow(info.info.win.window, SW_SHOWNOACTIVATE);
    toggleCompactWindow();
    // SDL may activate the stream while changing a restored window's z-order.
    // Hand focus back only if our window actually took it.
    if (GetForegroundWindow() == info.info.win.window && IsWindow(foreground))
        SetForegroundWindow(foreground);
}

void Session::toggleCompactWindow()
{
    if (!m_Compact) {
        m_CaptureBeforeCompact = m_IslandOpen ? m_PreviousCapture : m_InputHandler->isCaptureActive();
        m_PreCompactFullscreen = SDL_GetWindowFlags(m_Window) & SDL_WINDOW_FULLSCREEN;
        if (m_PreCompactFullscreen) toggleFullscreen();
        SDL_GetWindowPosition(m_Window, &m_PreCompactWindow.x, &m_PreCompactWindow.y);
        SDL_GetWindowSize(m_Window, &m_PreCompactWindow.w, &m_PreCompactWindow.h);
        SDL_Rect bounds{};
        if (SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(m_Window), &bounds) != 0) {
            if (m_PreCompactFullscreen) toggleFullscreen();
            return;
        }
        int width = qBound(240, bounds.w / 4, 480);
        int height = qMin(bounds.h / 2, width * m_StreamConfig.height / qMax(1, m_StreamConfig.width));
        SDL_SetWindowAlwaysOnTop(m_Window, SDL_TRUE);
        SDL_SetWindowSize(m_Window, width, height);
        SDL_SetWindowPosition(m_Window, bounds.x + bounds.w - width - 24, bounds.y + bounds.h - height - 48);
    } else {
        SDL_SetWindowAlwaysOnTop(m_Window, SDL_FALSE);
        SDL_SetWindowSize(m_Window, m_PreCompactWindow.w, m_PreCompactWindow.h);
        SDL_SetWindowPosition(m_Window, m_PreCompactWindow.x, m_PreCompactWindow.y);
        if (m_PreCompactFullscreen) toggleFullscreen();
    }
    m_Compact = !m_Compact;
    setIslandOpen(false);
    m_InputHandler->suspendDeviceMotion(m_Compact);
    m_TouchGamepad.dirty = true;
    if (m_Compact) {
        m_Microphone.stop();
        stopStreamTextInput();
        if (m_PenInput) m_PenInput->cancel();
        m_TouchGamepad.release();
        m_InputHandler->releaseIslandInputs();
        m_InputHandler->setCaptureActive(false);
        m_OverlayManager.setGraphicSurface(Overlay::OverlayControlIsland, nullptr);
    } else {
        snapshotIslandInputs();
        m_InputHandler->setCaptureActive(m_CaptureBeforeCompact);
        drawIsland();
    }
    drawTouchGamepad();
    drawPinnedStats();
    drawMouseModeStatus();
}

void Session::drawTouchGamepad()
{
    if (!m_TouchGamepad.dirty || m_LastWindowSize.isEmpty()) return;
    m_TouchGamepad.dirty = false;
    m_TouchGamepad.swapFaceButtons = m_Preferences->swapFaceButtons;
    SDL_Surface* surface = nullptr;
    if (m_TouchGamepad.enabled() && !m_IslandOpen && !m_Compact)
        surface = toSurface(m_TouchGamepad.paint(m_LastWindowSize));
    m_OverlayManager.setGraphicSurface(Overlay::OverlayTouchGamepad, surface);
}

void Session::drawIsland()
{
    if (m_Compact || !m_IslandReady || (m_CoverFade.isValid() && !m_IslandOpen))
        return;
    int ww, wh;
    SDL_GetWindowSize(m_Window, &ww, &wh);
    if (ww < 8 || wh < 8)
        return;
    if (!m_IslandIdle.isValid())
        m_IslandIdle.start();
    m_TouchGamepad.pixelRatio = qMax(1., double(m_QtWindow->devicePixelRatio()));
    if (m_LastWindowSize != QSize(ww, wh)) m_TouchGamepad.dirty = true;
    m_LastWindowSize = QSize(ww, wh);
    drawTouchGamepad();
    m_IslandScale = qMin(qMax(1., double(m_QtWindow->devicePixelRatio())), qMin(ww / 330., wh / 260.));
    const int margin = qMin(qRound(24 * m_IslandScale), qMin(ww, wh) / 8);
    const qreal w = qMin(qreal(PanelWidth), (ww - 2 * margin) / m_IslandScale);
    const qreal inner = w - 28;
    const qreal end = m_IslandOpen ? 1 : 0;
    const qint64 now = m_SessionTime.elapsed();
    const double dt = qBound(0., (now - m_LastAnimationFrame) / 1000., m_MotionActive ? .1 : .016);
    m_LastAnimationFrame = now;
    m_MotionActive = false;
    auto spring = [&](IslandSpring& s, double target, double stiffness, double damping, bool snap = false) {
        return s.advance(target, stiffness, damping, dt, snap || m_ReducedMotion, m_MotionActive);
    };
    const auto progress = [&](QElapsedTimer& timer, int duration) {
        if (!timer.isValid())
            return 1.;
        double t = m_ReducedMotion ? 1. : qMin(1., timer.elapsed() / double(duration));
        if (t == 1.)
            timer.invalidate();
        static const QEasingCurve water = [] {
            QEasingCurve curve(QEasingCurve::BezierSpline);
            curve.addCubicBezierSegment({ .26, .08 }, { .24, 1 }, { 1, 1 });
            return curve;
        }();
        return water.valueForProgress(t);
    };
    m_Expansion = m_TransitionFrom + (end - m_TransitionFrom) * progress(m_IslandTransition, 420);
    const qreal pageProgress = progress(m_PageTransition, 260);
    const bool alerted = m_Alert != StreamAlert::None && m_Preferences->connectionWarnings;
    const QColor statusColor = m_Alert == StreamAlert::Network ? Danger
        : m_Alert != StreamAlert::None                         ? Warning
                                                               : Healthy;
    const QString host = tr("Host"), network = tr("Network"), decoder = tr("Decoder");
    const QString alertName = m_Alert == StreamAlert::Network ? network
        : m_Alert == StreamAlert::Decode                      ? decoder
                                                              : host;
    const double alertMs = m_Alert == StreamAlert::Network ? m_Sample.networkMs
        : m_Alert == StreamAlert::Decode                   ? m_Sample.decodeMs
                                                           : m_Sample.hostMs;
    qreal bodyHeight = 0;
    const QPicture body = paintIslandPage(inner, dt, bodyHeight);
    const qreal fullHeight = qMin(Header + bodyHeight + 14, (wh - 2 * margin) / m_IslandScale);
    m_ContentClip = QRectF(14, Header, inner, qMax(0., fullHeight - Header - 14));
    m_MaxScroll = qMax(0., bodyHeight - m_ContentClip.height());
    m_Scroll = qBound(0., m_Scroll, m_MaxScroll);
    const qreal closedWidth = 56 + 96 * spring(m_AlertSpring, alerted ? 1. : 0., 240, .77);
    const qreal width = closedWidth + (w - closedWidth) * m_Expansion;
    const qreal measuredHeight = spring(m_HeightSpring, fullHeight, 260, .84);
    const qreal height = 56 + (measuredHeight - 56) * m_Expansion;
    m_IslandExtent = QSize(qCeil(width * m_IslandScale), qCeil(height * m_IslandScale));
    if (m_LegacyIslandPosition.x() >= 0) {
        setIslandAnchor(m_LegacyIslandPosition);
        m_LegacyIslandPosition = { -1, -1 };
    }
    const qreal targetX = margin + qMax(0, ww - 2 * margin - m_IslandExtent.width()) * m_IslandAnchor.x();
    const qreal targetY = margin + qMax(0, wh - 2 * margin - m_IslandExtent.height()) * m_IslandAnchor.y();
    m_IslandOrigin = {
        qBound(0, qRound(spring(m_OriginX, targetX, 280, .63, m_IslandDragging)), qMax(0, ww - m_IslandExtent.width())),
        qBound(0, qRound(spring(m_OriginY, targetY, 280, .63, m_IslandDragging)), qMax(0, wh - m_IslandExtent.height()))
    };
    const int pad = qCeil(qMax(8., qMax(width, height) * .12) * m_IslandScale);
    QImage image(m_IslandExtent + QSize(2 * pad, 2 * pad), QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.translate(pad, pad);
    p.scale(m_IslandScale, m_IslandScale);
    p.setRenderHint(QPainter::Antialiasing);
    if (!m_AppearanceStarted) {
        m_Appearance.snap(0);
        m_AppearanceStarted = true;
    }
    const double show = spring(m_Appearance, 1, 260, .62);
    const double idle = spring(m_IdleOpacity, m_OrbDimmed && !m_IslandOpen && !alerted && !m_Microphone.enabled() ? .42 : 1., 220, .85);
    p.setOpacity(qBound(0., show * idle, 1.));
    const qreal cx = width / 2, cy = height / 2;
    const qreal speed = m_IslandDragging ? qMin(.22, std::hypot(m_DragVelocity.x(), m_DragVelocity.y()) / 3200.) : 0;
    const bool horizontal = qAbs(m_DragVelocity.x()) >= qAbs(m_DragVelocity.y());
    const double sx = spring(m_DragStretchX, horizontal ? 1. + speed : 1. / (1. + speed), 280, .63);
    const double sy = spring(m_DragStretchY, horizontal ? 1. / (1. + speed) : 1. + speed, 280, .63);
    p.translate(cx, cy);
    p.scale((.78 + .22 * show) * sx, (.78 + .22 * show) * sy);
    p.translate(-cx, -cy);
    QRectF panel(0, 0, width, height);
    const qreal radius = 28 + 10 * m_Expansion;
    glass(p, panel, radius, QColor(16, 24, 37, qRound(33 + 23 * m_Expansion)));
    QPainterPath border;
    border.addRoundedRect(panel, radius, radius);
    p.setClipPath(border);
    if (m_Expansion < .6) {
        p.save();
        p.setOpacity(p.opacity() * qMax(0., 1. - 3 * m_Expansion));
        const qreal x = alerted ? 20 : width / 2 - 9;
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(alerted ? statusColor : Ink, 2));
        p.drawEllipse(QRectF(x, height / 2 - 9, 18, 18));
        if (m_Microphone.enabled()) {
            p.setPen(Qt::NoPen);
            p.setBrush(m_Microphone.state() == StreamMicrophone::State::Recording ? Healthy : Warning);
            p.drawEllipse(QRectF(x + 4, height / 2 - 5, 10, 10));
        }
        if (alerted)
            label(p, { x + 26, 0, width - x - 30, height },
                alertName + (alertMs >= 0 ? " " + number(alertMs, 0) + " ms" : ""), 15, true);
        p.restore();
    }
    if (m_Expansion > .4) {
        p.setOpacity(p.opacity() * qMin(1., (m_Expansion - .4) / .45));
        p.setBrush(QColor(255, 255, 255, 110));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF((width - 36) / 2, 9, 36, 3), 1.5, 1.5);
        QRectF tabs(14, 20, inner, 48);
        glass(p, tabs, 22, RowFill, m_ShowFocus && m_IslandRow == Tabs);
        const qreal tabWidth = (inner - 8) / 4;
        const qreal tabIndex = spring(m_TabSpring, int(m_Page), 215, .52);
        glass(p, { 18 + tabIndex * tabWidth, 24, tabWidth, 40 }, 19, QColor(190, 225, 240, 60));
        const QStringList names { tr("Status"), tr("Picture"), tr("Input"), tr("End") };
        for (int i = 0; i < 4; ++i)
            label(p, { 18 + i * tabWidth, 24, tabWidth, 40 }, names[i], 15, i == int(m_Page), Qt::AlignCenter);
        p.setClipRect(m_ContentClip, Qt::IntersectClip);
        if (pageProgress < 1 && !m_OutgoingPage.isNull()) {
            p.save();
            p.setOpacity(p.opacity() * (1 - pageProgress));
            p.translate(14 - pageProgress * 40 * m_PageDirection, Header - m_OutgoingScroll);
            p.drawPicture(0, 0, m_OutgoingPage);
            p.restore();
        }
        p.translate(14 + (1 - pageProgress) * 40 * m_PageDirection, Header - m_Scroll);
        p.setOpacity(p.opacity() * pageProgress);
        p.drawPicture(0, 0, body);
        if (m_ShowFocus && m_IslandRow != Tabs) {
            for (const auto& hit : m_Hits)
                if (hit.action == m_IslandRow) {
                    QRectF lens = hit.rect.adjusted(1, 1, -1, -1);
                    lens.moveTop(spring(m_FocusY, lens.y(), 420, .83));
                    lens.setHeight(spring(m_FocusHeight, lens.height(), 420, .88));
                    p.setBrush(QColor(255, 255, 255, 22));
                    p.setPen(QPen(QColor(255, 255, 255, 235), 2));
                    p.drawRoundedRect(lens, 18, 18);
                    break;
                }
        } else
            m_FocusY.initialized = false;
        m_CurrentPagePicture = body;
    }
    p.end();
    if (auto* surface = toSurface(image))
        m_OverlayManager.setGraphicSurface(Overlay::OverlayControlIsland, surface, m_IslandOrigin - QPoint(pad, pad));
}

void Session::focusIslandRow(int direction)
{
    int index = -1;
    for (int i = 0; i < m_Hits.size(); ++i)
        if (m_Hits[i].action == m_IslandRow)
            index = i;
    const int next = (index + 1 + direction + m_Hits.size() + 1) % (m_Hits.size() + 1) - 1;
    m_IslandRow = next < 0 ? Tabs : m_Hits[next].action;
    if (next < 0)
        m_Scroll = 0;
    else {
        auto rect = m_Hits[next].rect;
        m_Scroll = qBound(0., qBound(rect.bottom() - m_ContentClip.height(), m_Scroll, rect.top()), m_MaxScroll);
    }
}

QVariant Session::islandChoiceValue(int row) const
{
    auto pref = [&](const char* key) { return m_PictureChanges.value(key, m_Preferences->property(key)).toInt(); };
    switch (row) {
    case SuperMode:
        return m_DraftSuperMode;
    case Resolution:
        return QSize(pref("width"), pref("height"));
    case FrameRate:
        return m_DraftFps;
    case Codec:
        return pref("videoCodecConfig");
    case Pacing:
        return pref("pacingMode");
    case Audio:
        return pref("audioConfig");
    default:
        return {};
    }
}

QVariantList Session::islandChoices(int row) const
{
    QVariantList values;
    switch (row) {
    case SuperMode:
        values = { "host", "client", "custom" };
        break;
    case Resolution:
        values = { QSize(1280, 720), QSize(1920, 1080), QSize(1920, 1200), QSize(2560, 1440), QSize(2560, 1600),
            QSize(3840, 2160) };
        break;
    case FrameRate:
        values = m_DisplayFrameRates;
        break;
    case Codec:
        values = { 0, 1, 2, 4 };
        break;
    case Pacing:
        values = { 0, 1, 2, 3 };
        break;
    case Audio:
        values = { 0, 1, 2 };
        break;
    default:
        return {};
    }
    const auto current = islandChoiceValue(row);
    if (!values.contains(current))
        values.append(current);
    return values;
}

QString Session::islandChoiceLabel(int row, const QVariant& value) const
{
    switch (row) {
    case SuperMode:
        return value == "host"  ? tr("Follow host display")
            : value == "client" ? tr("Follow client display")
                                : tr("Custom");
    case Resolution:
        return dimensions(value.toSize());
    case FrameRate:
        return QStringLiteral("%1 %2").arg(value.toInt()).arg(m_SuperEnabled ? "Hz" : "FPS");
    case Codec:
        return QStringList { tr("Automatic"), "H.264", "HEVC", "HEVC", "AV1" }.value(value.toInt());
    case Pacing:
        return QStringList { tr("Lowest latency"), tr("Balanced"), tr("Cap FPS"), tr("Smoothest video") }.value(value.toInt());
    case Audio:
        return QStringList { tr("Stereo"), "5.1", "7.1" }.value(value.toInt());
    default:
        return {};
    }
}

void Session::selectIslandChoice(int row, const QVariant& value)
{
    auto set = [&](const char* key, int selected) {
        if (m_Preferences->property(key).toInt() == selected)
            m_PictureChanges.remove(key);
        else
            m_PictureChanges[key] = selected;
    };
    switch (row) {
    case SuperMode:
        m_DraftSuperMode = value.toString();
        if (m_DraftSuperMode != "custom" && m_DraftSuperMode != m_SuperMode && m_DraftDesktopHz == m_DesktopHz)
            updateLiveDesktop(true);
        break;
    case Resolution:
        set("width", value.toSize().width());
        set("height", value.toSize().height());
        break;
    case FrameRate:
        m_DraftFps = value.toInt();
        break;
    case Codec:
        set("videoCodecConfig", value.toInt());
        break;
    case Pacing:
        set("pacingMode", value.toInt());
        break;
    case Audio:
        set("audioConfig", value.toInt());
        break;
    }
}

void Session::moveIslandSlider(qreal localX, bool commit)
{
    const qreal x = localX - m_ContentClip.left();
    const auto maxRate = m_Preferences->unlockBitrate ? 500000 : qMax(150000, m_StreamConfig.bitrate);
    const auto fraction = qBound(0., (x - 19) / (m_ContentClip.width() - 38), 1.);
    if (m_DragSlider == Bitrate)
        m_DraftBitrate = qBound(500, qRound((500 + fraction * (maxRate - 500)) / 500.) * 500, maxRate);
    else {
        m_SliderPreview = qRound(fraction * (m_DragSlider == PadOpacity ? 100 : 200));
        if (commit) setInputSlider(m_DragSlider, m_SliderPreview);
    }
    drawIsland();
}

void Session::setInputSlider(int row, int value)
{
    const char* key = row == PadOpacity ? "touchGamepadOpacity" : "deviceVibrationStrength";
    if (m_Preferences->property(key).toInt() == value) return;
    (m_SharedPreferences ? m_SharedPreferences : m_Preferences)->saveIslandChanges({{QString::fromLatin1(key), value}});
    m_Preferences->setProperty(key, value);
    if (row == PadOpacity) {
        m_TouchGamepad.opacity = value;
        m_TouchGamepad.dirty = true;
    } else m_InputHandler->applyIslandPreferences(*m_Preferences);
}

void Session::activateIslandRow(int row, int dir)
{
    if (m_NumberField >= 0 && m_NumberField != row) {
        handleIslandNumber(SDLK_RETURN);
        if (m_NumberField >= 0)
            return;
    }
    const auto edit = [&](const char* key, QVariant value) {
        if (m_Preferences->property(key).toInt() == value.toInt())
            m_PictureChanges.remove(key);
        else
            m_PictureChanges.insert(key, value);
    };
    const auto current = [&](const char* key) { return m_PictureChanges.value(key, m_Preferences->property(key)); };
    const auto flip = [&](const char* key) { edit(key, !current(key).toBool()); };
    const auto live = [&](const char* key, bool currentValue) {
        applyLivePreference(key, !currentValue);
        m_InputHandler->applyIslandPreferences(*m_Preferences);
    };
    if (row >= FirstOption && m_ExpandedChoice >= 0) {
        auto options = islandChoices(m_ExpandedChoice);
        const int index = row - FirstOption;
        m_IslandRow = m_ExpandedChoice;
        m_ExpandedChoice = -1;
        if (index < options.size())
            selectIslandChoice(m_IslandRow, options[index]);
        return;
    }
    if (islandChoiceValue(row).isValid()) {
        if (dir == 0) {
            if (m_ExpandedChoice == row)
                m_ExpandedChoice = -1;
            else {
                if (m_VisibleChoices != row)
                    m_ChoiceReveal.snap(0);
                m_VisibleChoices = m_ExpandedChoice = row;
            }
        } else {
            const auto values = islandChoices(row);
            const int index = values.indexOf(islandChoiceValue(row));
            selectIslandChoice(row, values.at(qBound(0, index + dir, int(values.size()) - 1)));
        }
        return;
    }
    switch (row) {
    case Tabs:
        changeIslandPage(int(m_Page) + dir);
        break;
    case Pin:
        togglePinnedStats();
        break;
    case Microphone:
        if (m_Microphone.enabled()) m_Microphone.stop();
        else if (!m_Compact && SDL_GetKeyboardFocus() == m_Window) m_Microphone.start();
        break;
    case PinTraffic:
        m_PinTraffic = !m_PinTraffic;
        QSettings().setValue("pinTraffic", m_PinTraffic);
        drawPinnedStats();
        break;
    case UnlockFps:
        flip("unlockFrameRates");
        refreshDisplayFrameRates();
        if (!current("unlockFrameRates").toBool() && !m_DisplayFrameRates.contains(m_DraftFps)) {
            int limited = m_DisplayFrameRates.first().toInt();
            for (const auto& rate : m_DisplayFrameRates)
                if (rate.toInt() <= m_DraftFps) limited = rate.toInt();
            m_DraftFps = limited;
        }
        break;
    case VolumeKeys: live("volumeKeysToHost", m_Preferences->volumeKeysToHost); break;
    case EditPicture:
        m_EditingPicture = true;
        m_IslandRow = Tabs;
        m_Scroll = 0;
        m_OutgoingPage = m_CurrentPagePicture;
        m_OutgoingScroll = 0;
        m_PageDirection = 1;
        m_PageTransition.start();
        break;
    case Bitrate:
        m_DraftBitrate = qBound(500, m_DraftBitrate + (dir < 0 ? -1000 : 1000),
            m_Preferences->unlockBitrate ? 500000 : qMax(150000, m_StreamConfig.bitrate));
        break;
    case DesktopWidth:
    case DesktopHeight:
    case DesktopHz:
        if (m_NumberField != row) {
            m_NumberField = row;
            m_NumberText.clear();
            m_ExpandedChoice = -1;
        } else
            handleIslandNumber(SDLK_RETURN);
        break;
    case ApplyDesktop:
        updateLiveDesktop(true);
        break;
    case Hdr:
        flip("enableHdr");
        break;
    case HostAudio:
        flip("playAudioOnHost");
        break;
    case Optimize:
        flip("gameOptimizations");
        break;
    case ExitMute:
        flip("muteHostAudioOnExit");
        break;
    case MouseMode:
        live("absoluteMouseMode", m_InputHandler->absoluteMouseMode());
        break;
    case TouchMode:
        live("absoluteTouchMode", m_Preferences->absoluteTouchMode);
        break;
    case SwapMouse:
        live("swapMouseButtons", m_Preferences->swapMouseButtons);
        break;
    case SwapFace:
        live("swapFaceButtons", m_Preferences->swapFaceButtons);
        break;
    case GamepadMouse:
        live("gamepadMouse", m_Preferences->gamepadMouse);
        break;
    case SuperToggle:
        updateLiveDesktop(!m_SuperEnabled);
        break;
    case Stretch: {
        bool enabled = !m_Preferences->stretchVideo;
        applyLivePreference("stretchVideo", enabled);
        StreamUtils::setStretchVideo(enabled);
        SDL_Event reset{};
        reset.type = SDL_RENDER_DEVICE_RESET;
        SDL_PushEvent(&reset);
        break;
    }
    case ScrollStick:
    case Vibration: {
        const bool scroll = row == ScrollStick;
        const char* property = scroll ? "scrollStick" : "rumbleStrength";
        int value = scroll ? (m_Preferences->scrollStick + (dir < 0 ? 2 : 1)) % 3
                           : (m_Preferences->rumbleStrength + (dir < 0 ? 100 : 10)) % 110;
        (m_SharedPreferences ? m_SharedPreferences : m_Preferences)->saveIslandChanges({{QString::fromLatin1(property), value}});
        m_Preferences->setProperty(property, value);
        m_InputHandler->applyIslandPreferences(*m_Preferences);
        break;
    }
    case SystemAudioEffects:
        flip("allowSystemAudioEffects");
        break;
    case TouchVibration:
        live("touchGamepadVibration", m_Preferences->touchGamepadVibration);
        break;
    case FallbackVibration:
        live("deviceVibrationFallback", m_Preferences->deviceVibrationFallback);
        break;
    case FallbackStrength:
        setInputSlider(row, qBound(0, m_Preferences->deviceVibrationStrength + (dir < 0 ? -1 : 1), 200));
        break;
    case SideButtons:
        live("mouseSideButtons", m_Preferences->mouseSideButtons);
        break;
    case ScreenPad:
        if (m_TouchGamepad.enabled()) m_TouchGamepad.disable();
        else if (!m_TouchGamepad.enable()) m_IslandMessage = QString::fromUtf8(SDL_GetError());
        applyLivePreference("touchGamepadEnabled", m_TouchGamepad.enabled());
        m_InputHandler->applyIslandPreferences(*m_Preferences);
        break;
    case PadOpacity:
        setInputSlider(row, qBound(0, m_TouchGamepad.opacity + (dir < 0 ? -1 : 1), 100));
        break;
    case PadLayout:
        setIslandOpen(false);
        m_InputHandler->setCaptureActive(false);
        m_TouchGamepad.beginEdit();
        m_InputHandler->suspendDeviceMotion(true);
        drawTouchGamepad();
        break;
    case Keyboard:
        setIslandOpen(false);
        toggleStreamKeyboard();
        break;
    case CompactWindow:
        toggleCompactWindow();
        break;
    case Restart:
        m_PictureChanges.clear();
        m_DraftFps = m_StreamConfig.fps;
        m_DraftBitrate = m_StreamConfig.bitrate;
        Q_FALLTHROUGH();
    case Reconnect:
        if (!m_DisplayUpdate.valid()) {
            m_ReconnectFps = m_DraftFps;
            interrupt();
        }
        break;
    case Disconnect:
        if (!m_DisplayUpdate.valid()) {
            m_KeepHostApp = true;
            interrupt();
        }
        break;
    case Quit:
        if (m_DisplayUpdate.valid())
            break;
        if (m_QuitTimer.isValid() && m_QuitTimer.elapsed() < 4000) {
            m_ShouldExit = m_ExitOnQuitConfirmation;
            m_ConfirmQuit = true;
            interrupt();
        } else
            m_QuitTimer.start();
        break;
    }
}

bool Session::handleIslandNumber(SDL_Keycode key)
{
    if (m_NumberField < 0)
        return false;
    if (key == SDLK_ESCAPE) {
        m_NumberField = -1;
        return true;
    }
    if (key >= SDLK_0 && key <= SDLK_9) {
        if (m_NumberText.size() < 5)
            m_NumberText.append(QChar('0' + int(key - SDLK_0)));
    } else if (key == SDLK_BACKSPACE)
        m_NumberText.chop(1);
    else if (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN) {
        int initial = m_NumberField == DesktopHz ? m_DraftDesktopHz
            : m_NumberField == DesktopWidth      ? m_DraftDesktopSize.width()
                                                 : m_DraftDesktopSize.height();
        int value = m_NumberText.isEmpty() ? initial : m_NumberText.toInt();
        m_NumberText = QString::number(qBound(
            1, value + (key == SDLK_RIGHT || key == SDLK_UP ? 1 : -1), m_NumberField == DesktopHz ? 1000 : 16384));
    } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        const int value = m_NumberText.toInt();
        if (!m_NumberText.isEmpty() && (value < 1 || value > (m_NumberField == DesktopHz ? 1000 : 16384))) {
            m_IslandMessage = tr("Enter a value from 1 to %1").arg(m_NumberField == DesktopHz ? 1000 : 16384);
            return true;
        }
        if (value > 0) {
            if (m_NumberField == DesktopHz)
                m_DraftDesktopHz = value;
            else if (m_NumberField == DesktopWidth)
                m_DraftDesktopSize.setWidth(value);
            else
                m_DraftDesktopSize.setHeight(value);
        }
        m_NumberField = -1;
        m_IslandMessage.clear();
    }
    return true;
}

bool Session::handleIslandEvent(const SDL_Event& e)
{
    if (!m_IslandReady && !m_Compact) {
        // A close before the first frame cannot display a confirmation. Keep the host app running.
        if (e.type == SDL_QUIT)
            m_KeepHostApp = true;
        return false;
    }
    if (e.type == SDL_QUIT && !m_UnexpectedTermination && (m_Preferences->quitAppAfter || m_ExitOnQuitConfirmation)
        && !m_ShouldExit && !m_Cancelled && !m_ConfirmQuit && !m_KeepHostApp && !reconnectRequested()) {
        if (m_Compact) toggleCompactWindow();
        setIslandOpen(true);
        changeIslandPage(int(IslandPage::End));
        m_IslandRow = Quit;
        m_QuitTimer.start();
        m_ShowFocus = true;
        drawIsland();
        return true;
    }

    if (m_TouchGamepad.editing()) {
        m_TouchGamepad.handle(e, m_LastWindowSize);
        if (!m_TouchGamepad.editing()) {
            m_InputHandler->setCaptureActive(m_PreviousCapture);
            setIslandOpen(true);
            changeIslandPage(int(IslandPage::Input));
        }
        drawTouchGamepad();
        if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP || (e.type >= SDL_MOUSEMOTION && e.type <= SDL_MOUSEWHEEL)
                || (e.type >= SDL_FINGERDOWN && e.type <= SDL_FINGERMOTION)
                || (e.type >= SDL_CONTROLLERAXISMOTION && e.type <= SDL_CONTROLLERBUTTONUP)) return true;
    }
    if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) m_TouchGamepad.release();
    const Uint32 chord = (1u << (m_Preferences->islandChord ? SDL_CONTROLLER_BUTTON_START : SDL_CONTROLLER_BUTTON_BACK)) | (1u << SDL_CONTROLLER_BUTTON_LEFTSHOULDER)
        | (1u << SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    if (e.type == SDL_CONTROLLERDEVICEREMOVED)
        m_IslandChordButtons.remove(e.cdevice.which);
    if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
        m_IslandChordButtons.clear();
    if (e.type == SDL_CONTROLLERBUTTONUP && e.cbutton.button < 32)
        m_IslandChordButtons[e.cbutton.which] &= ~(1u << e.cbutton.button);
    if (!m_IslandOpen && consumeHeldInput(e))
        return true;
    const bool key = e.type == SDL_KEYDOWN && !e.key.repeat;
    const bool pad = e.type == SDL_CONTROLLERBUTTONDOWN;
    SDL_Keycode action = key ? e.key.keysym.sym : SDLK_UNKNOWN;
    bool toggle = key && (m_Preferences->islandKey ? action == SDLK_F8 : (action == SDLK_m && (e.key.keysym.mod & KMOD_CTRL) && (e.key.keysym.mod & KMOD_ALT)
        && (e.key.keysym.mod & KMOD_SHIFT)));
    if (pad) {
        const auto id = e.cbutton.button;
        // SDL may queue several edges before the UI thread runs. Reconstruct the chord from
        // those ordered edges; polling the device here can already observe a later release.
        if (id < 32 && (chord & (1u << id))) {
            auto& held = m_IslandChordButtons[e.cbutton.which];
            const auto previous = held;
            held |= 1u << id;
            toggle = previous != chord && held == chord;
        }
        switch (id) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
            action = SDLK_UP;
            break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
            action = SDLK_DOWN;
            break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
            action = SDLK_LEFT;
            break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
            action = SDLK_RIGHT;
            break;
        case SDL_CONTROLLER_BUTTON_A:
            action = SDLK_RETURN;
            break;
        case SDL_CONTROLLER_BUTTON_B:
            action = SDLK_ESCAPE;
            break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
            action = SDLK_PAGEUP;
            break;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
            action = SDLK_PAGEDOWN;
            break;
        }
    }
    if (m_Compact) {
        // Restore on release so the activating click or key cannot reach the host.
        const bool restore = (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) ||
                e.type == SDL_FINGERUP || (e.type == SDL_KEYUP && e.key.keysym.sym == SDLK_RETURN);
        if (restore || toggle) {
            toggleCompactWindow();
            if (toggle) setIslandOpen(true);
            return true;
        }
        if ((e.type >= SDL_KEYDOWN && e.type <= SDL_TEXTINPUT) ||
            (e.type >= SDL_MOUSEMOTION && e.type <= SDL_MOUSEWHEEL) ||
            (e.type >= SDL_FINGERDOWN && e.type <= SDL_FINGERMOTION) ||
            (e.type >= SDL_CONTROLLERAXISMOTION && e.type <= SDL_CONTROLLERBUTTONUP) ||
            (e.type >= SDL_CONTROLLERTOUCHPADDOWN && e.type <= SDL_CONTROLLERSENSORUPDATE))
            return true;
    }
    if (toggle) {
        m_ShowFocus = true;
        setIslandOpen(!m_IslandOpen);
        return true;
    }

    const bool touch = e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP;
    const bool mouseDown = e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT;
    const bool mouseUp = e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT;
    const bool motion = e.type == SDL_MOUSEMOTION;
    if (touch || mouseDown || mouseUp || motion) {
        bool press = mouseDown || e.type == SDL_FINGERDOWN;
        const bool release = mouseUp || e.type == SDL_FINGERUP;
        const QPoint pos = touch
            ? QPoint(qRound(e.tfinger.x * m_LastWindowSize.width()), qRound(e.tfinger.y * m_LastWindowSize.height()))
            : motion ? QPoint(e.motion.x, e.motion.y)
                     : QPoint(e.button.x, e.button.y);
        const QPointF local = QPointF(pos - m_IslandOrigin) / m_IslandScale;
        const bool inside = QRect(m_IslandOrigin, m_IslandExtent).contains(pos);
        if (touch && !m_IslandOpen && (!press || !inside) && m_IslandFinger != e.tfinger.fingerId
                && m_TouchGamepad.handle(e, m_LastWindowSize)) {
            drawTouchGamepad();
            return true;
        }
        const bool localPointer = touch || SDL_GetRelativeMouseMode() == SDL_FALSE;
        if (touch && !press && e.tfinger.fingerId != m_IslandFinger)
            return m_IslandOpen;
        if (touch && press && m_IslandFinger != -1)
            return m_IslandOpen;
        if (m_DragSlider >= 0) {
            moveIslandSlider(local.x(), release);
            if (release) {
                m_DragSlider = -1;
                m_IslandFinger = -1;
            }
            return true;
        }
        if (press && m_IslandOpen && m_ContentClip.contains(local)) {
            const auto pt = local - m_ContentClip.topLeft() + QPointF(0, m_Scroll);
            for (const auto& hit : m_Hits)
                if ((hit.action == Bitrate || hit.action == PadOpacity || hit.action == FallbackStrength) && hit.rect.contains(pt)) {
                    m_DragSlider = m_IslandRow = hit.action;
                    if (touch)
                        m_IslandFinger = e.tfinger.fingerId;
                    moveIslandSlider(local.x(), false);
                    return true;
                }
        }
        if (touch && press && m_IslandOpen && m_ContentClip.contains(local)) {
            m_IslandFinger = e.tfinger.fingerId;
            m_TouchScrolling = true;
            m_TouchMoved = false;
            m_TouchStart = pos;
            m_TouchScrollOrigin = m_Scroll;
            return true;
        }
        if (touch && m_TouchScrolling) {
            const auto dy = (pos.y() - m_TouchStart.y()) / m_IslandScale;
            if (qAbs(dy) > 6)
                m_TouchMoved = true;
            if (m_TouchMoved) {
                m_Scroll = qBound(0., m_TouchScrollOrigin - dy, m_MaxScroll);
                drawIsland();
            }
            if (!release)
                return true;
            m_TouchScrolling = false;
            m_IslandFinger = -1;
            if (m_TouchMoved)
                return true;
            press = true;
        }
        if (press && localPointer && inside && (!m_IslandOpen || local.y() < 20)) {
            if (touch)
                m_IslandFinger = e.tfinger.fingerId;
            m_IslandDragging = true;
            m_DragMoved = false;
            m_DragOrigin = m_IslandOrigin;
            m_DragStart = pos;
            m_LastDragPos = pos;
            m_DragVelocity = {};
            m_DragClock.start();
            m_OrbDimmed = false;
            m_IslandIdle.restart();
            drawIsland();
            return true;
        }
        if (m_IslandDragging && !press) {
            const QPoint delta = pos - m_DragStart;
            if (std::hypot(delta.x(), delta.y()) > 8 * m_IslandScale)
                m_DragMoved = true;
            if (m_DragMoved) {
                const auto ms = qMax<qint64>(1, m_DragClock.restart());
                m_DragVelocity = QPointF(pos - m_LastDragPos) * (1000. / ms / m_IslandScale);
                m_LastDragPos = pos;
                setIslandAnchor(m_DragOrigin + delta);
                drawIsland();
            }
            if (release) {
                m_IslandDragging = false;
                m_IslandFinger = -1;
                if (m_DragMoved)
                    QSettings().setValue("controlIslandAnchor", m_IslandAnchor);
                else if (!m_IslandOpen) {
                    m_ShowFocus = false;
                    setIslandOpen(true);
                }
            }
            return true;
        }
        if (m_IslandOpen && press) {
            if (touch && !release)
                m_IslandFinger = e.tfinger.fingerId;
            m_ShowFocus = false;
            if (!inside) {
                setIslandOpen(false);
                return true;
            }
            if (local.y() >= 20 && local.y() < 68) {
                changeIslandPage(qBound(0, int((local.x() - 18) / ((m_ContentClip.width() - 8) / 4)), 3));
                return true;
            }
        }
        if (m_IslandOpen && m_ContentClip.contains(local) && (press || motion)) {
            const auto point = local - m_ContentClip.topLeft() + QPointF(0, m_Scroll);
            for (const auto& hit : m_Hits)
                if (hit.rect.contains(point)) {
                    const auto id = hit.action; // Activation may rebuild the hit list.
                    if (m_IslandRow != id && id != Quit)
                        m_QuitTimer.invalidate();
                    bool changed = m_IslandRow != id || !m_ShowFocus;
                    m_IslandRow = id;
                    m_ShowFocus = !touch;
                    if (press) {
                        activateIslandRow(id, 0);
                    }
                    if (changed || press)
                        drawIsland();
                    break;
                }
        }
        if (touch && release && m_IslandFinger == e.tfinger.fingerId) {
            m_IslandFinger = -1;
            return true;
        }
    }
    if (!m_IslandOpen)
        return false;
    if (e.type == SDL_MOUSEWHEEL) {
        m_Scroll = qBound(0., m_Scroll - e.wheel.y * 48., m_MaxScroll);
        drawIsland();
        return true;
    }
    if (e.type == SDL_CONTROLLERAXISMOTION && e.caxis.axis <= SDL_CONTROLLER_AXIS_LEFTY) {
        const QPair<int, int> axis(e.caxis.which, e.caxis.axis);
        if (qAbs(int(e.caxis.value)) < 8192)
            m_NavAxes.remove(axis);
        if (qAbs(int(e.caxis.value)) > 20000 && !m_NavAxes.contains(axis)) {
            m_NavAxes.insert(axis);
            if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY)
                action = e.caxis.value < 0 ? SDLK_UP : SDLK_DOWN;
            else
                action = e.caxis.value < 0 ? SDLK_LEFT : SDLK_RIGHT;
        }
    }
    if (action != SDLK_UNKNOWN) {
        m_ShowFocus = true;
        if (handleIslandNumber(action)) {
            drawIsland();
            return true;
        }
        switch (action) {
        case SDLK_ESCAPE:
        case SDLK_BACKSPACE:
            if (m_EditingPicture)
                changeIslandPage(int(IslandPage::Picture));
            else
                setIslandOpen(false);
            break;
        case SDLK_PAGEUP:
            changeIslandPage(int(m_Page) - 1);
            break;
        case SDLK_PAGEDOWN:
            changeIslandPage(int(m_Page) + 1);
            break;
        case SDLK_TAB:
            focusIslandRow(key && (e.key.keysym.mod & KMOD_SHIFT) ? -1 : 1);
            break;
        case SDLK_UP:
        case SDLK_DOWN:
            focusIslandRow(action == SDLK_UP ? -1 : 1);
            break;
        case SDLK_LEFT:
        case SDLK_RIGHT:
            if (m_IslandRow == Tabs || m_IslandRow == Bitrate || m_IslandRow == ScrollStick || m_IslandRow == Vibration || m_IslandRow == FallbackStrength || m_IslandRow == PadOpacity || islandChoiceValue(m_IslandRow).isValid())
                activateIslandRow(m_IslandRow, action == SDLK_LEFT ? -1 : 1);
            break;
        case SDLK_RETURN:
        case SDLK_SPACE:
        case SDLK_KP_ENTER:
            if (m_IslandRow == Tabs)
                focusIslandRow(1);
            else
                activateIslandRow(m_IslandRow, 0);
            break;
        }
        if (m_IslandRow != Quit)
            m_QuitTimer.invalidate();
        drawIsland();
    }
    return (e.type >= SDL_KEYDOWN && e.type <= SDL_MOUSEWHEEL) || touch || pad || e.type == SDL_CONTROLLERBUTTONUP
        || e.type == SDL_CONTROLLERAXISMOTION
        || (e.type >= SDL_CONTROLLERTOUCHPADDOWN && e.type <= SDL_CONTROLLERSENSORUPDATE);
}
#endif
