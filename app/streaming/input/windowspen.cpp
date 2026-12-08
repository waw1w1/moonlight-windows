#include "windowspen.h"
#include "xboxusb.h"
#include "streaming/session.h"
#include "streaming/streamutils.h"
#include <SDL_syswm.h>
#include <cmath>

namespace {
struct Angles {
    uint16_t rotation = LI_ROT_UNKNOWN;
    uint8_t tilt = LI_TILT_UNKNOWN;
};

Angles penAngles(const POINTER_PEN_INFO& info)
{
    Angles result;
    if ((info.penMask & (PEN_MASK_TILT_X | PEN_MASK_TILT_Y)) == (PEN_MASK_TILT_X | PEN_MASK_TILT_Y)) {
        // GameStream encodes one polar tilt angle and a clockwise orientation.
        // Invert the two projections used by the host to reconstruct X/Y tilt.
        constexpr double radians = 0.017453292519943295;
        const double x = std::tan(qBound(-89.999, double(info.tiltX), 89.999) * radians);
        const double y = std::tan(qBound(-89.999, double(info.tiltY), 89.999) * radians);
        result.tilt = uint8_t(qRound(std::atan(std::hypot(x, y)) / radians));
        if (x || y) result.rotation = uint16_t((qRound(std::atan2(-x, y) / radians) + 360) % 360);
        else result.rotation = 0;
    }
    if (result.tilt == LI_TILT_UNKNOWN && (info.penMask & PEN_MASK_ROTATION))
        result.rotation = uint16_t(info.rotation % 360);
    return result;
}
}

WindowsPenInput::WindowsPenInput(Session& stream) : session(stream) { attach(); }

WindowsPenInput::~WindowsPenInput()
{
    cancel();
    if (window) RemoveWindowSubclass(window, windowProc, 1);
}

void WindowsPenInput::attach()
{
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(session.m_Window, &info) || window == info.info.win.window) return;
    cancel();
    if (window) RemoveWindowSubclass(window, windowProc, 1);
    window = info.info.win.window;
    if (!SetWindowSubclass(window, windowProc, 1, reinterpret_cast<DWORD_PTR>(this))) window = nullptr;
}

void WindowsPenInput::mouseButtons(unsigned buttons)
{
    const int ids[] = {BUTTON_LEFT, BUTTON_RIGHT, BUTTON_MIDDLE};
    for (unsigned i = 0; i < 3; i++) {
        const auto bit = 1u << i;
        if ((buttons ^ mouseMask) & bit)
            LiSendMouseButtonEvent(buttons & bit ? BUTTON_ACTION_PRESS : BUTTON_ACTION_RELEASE, ids[i]);
    }
    mouseMask = buttons;
}

void WindowsPenInput::cancel()
{
    touch.clear();
    if (contact) cancelledId = remoteId;
    if (remote && native)
        LiSendPenEvent(LI_TOUCH_EVENT_CANCEL_ALL, LI_TOOL_TYPE_UNKNOWN, 0, 0, 0, 0, 0, 0, LI_ROT_UNKNOWN, LI_TILT_UNKNOWN);
    mouseButtons(0);
    contact = remote = false;
    lastPenButtons = 0;
    localId = remoteId = 0;
}

LRESULT CALLBACK WindowsPenInput::windowProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data)
{
    auto& input = *reinterpret_cast<WindowsPenInput*>(data);
    switch (msg) {
    case WM_DEVICECHANGE:
        XboxUsb::devicesChanged();
        break;
    case WM_TOUCH:
        input.touch.recordTouch(hwnd, w, l);
        break;
    case WM_POINTERDOWN: case WM_POINTERUP: case WM_POINTERUPDATE:
    case WM_POINTERENTER: case WM_POINTERLEAVE: case WM_POINTERCAPTURECHANGED:
        if (input.handle(msg, GET_POINTERID_WPARAM(w))) return 0;
        input.touch.recordPointer(hwnd, msg, GET_POINTERID_WPARAM(w));
        break;
    case WM_CANCELMODE: case WM_KILLFOCUS:
        input.cancel();
        break;
    case WM_NCDESTROY:
        input.cancel();
        RemoveWindowSubclass(hwnd, windowProc, 1);
        input.window = nullptr;
        break;
    }
    return DefSubclassProc(hwnd, msg, w, l);
}

bool WindowsPenInput::handle(UINT message, UINT32 id)
{
    if (cancelledId && cancelledId == id) {
        if (message == WM_POINTERDOWN || message == WM_POINTERENTER) cancelledId = 0;
        else {
            if (message == WM_POINTERUP || message == WM_POINTERLEAVE) cancelledId = 0;
            return true;
        }
    }
    if (message == WM_POINTERCAPTURECHANGED) {
        if (remote && remoteId == id) { cancel(); return true; }
        if (localId == id) localId = 0;
        return false;
    }
    POINTER_PEN_INFO info{};
    if (!GetPointerPenInfo(id, &info)) {
        if (message == WM_POINTERLEAVE && remote && remoteId == id) { cancel(); return true; }
        return false;
    }
    const auto flags = info.pointerInfo.pointerFlags;
    if (flags & POINTER_FLAG_CANCELED) {
        if (remote && remoteId == id) { cancel(); return true; }
        if (localId == id) localId = 0;
        return false;
    }
    if (id == localId) {
        if (message == WM_POINTERUP || message == WM_POINTERLEAVE) localId = 0;
        return false;
    }
    if (remote && id != remoteId) return false;
    RECT client{};
    POINT point = info.pointerInfo.ptPixelLocation;
    if (!ScreenToClient(window, &point) || !GetClientRect(window, &client) || client.right <= 0 || client.bottom <= 0)
        return false;
    int width, height;
    SDL_GetWindowSize(session.m_Window, &width, &height);
    QPoint pos(qRound(double(point.x) * width / client.right), qRound(double(point.y) * height / client.bottom));
    const bool local = !session.m_IslandReady || session.m_Compact || session.m_IslandOpen || session.m_TouchGamepad.editing() ||
        (!contact && (QRect(session.m_IslandOrigin, session.m_IslandExtent).contains(pos) ||
                      session.m_TouchGamepad.containsControl(pos, QSize(width, height))));
    if (local) {
        if (remote) cancel();
        if (message == WM_POINTERDOWN) localId = id;
        return false;
    }
    SDL_Rect src{0, 0, session.m_StreamConfig.width, session.m_StreamConfig.height};
    SDL_Rect dst{0, 0, client.right, client.bottom};
    if (src.w <= 0 || src.h <= 0) return false;
    StreamUtils::scaleSourceToDestinationSurface(&src, &dst);
    if (dst.w <= 0 || dst.h <= 0) return false;
    const float x = qBound(0.f, float(point.x - dst.x) / dst.w, 1.f);
    const float y = qBound(0.f, float(point.y - dst.y) / dst.h, 1.f);
    const bool touching = (flags & POINTER_FLAG_INCONTACT) != 0 && message != WM_POINTERUP;
    const bool eraser = info.penFlags & (PEN_FLAG_INVERTED | PEN_FLAG_ERASER);
    const auto tool = eraser ? LI_TOOL_TYPE_ERASER : LI_TOOL_TYPE_PEN;
    unsigned buttons = 0;
    if ((info.penFlags & PEN_FLAG_BARREL) || (flags & POINTER_FLAG_SECONDBUTTON)) buttons |= LI_PEN_BUTTON_PRIMARY;
    if (flags & POINTER_FLAG_THIRDBUTTON) buttons |= LI_PEN_BUTTON_SECONDARY;
    const bool leaving = message == WM_POINTERLEAVE;
    if (leaving && contact) { cancel(); cancelledId = 0; return true; }
    const bool buttonOnly = remote && message == WM_POINTERUPDATE && buttons != lastPenButtons &&
                            info.pointerInfo.ButtonChangeType != POINTER_CHANGE_NONE;
    const auto type = leaving ? LI_TOUCH_EVENT_HOVER_LEAVE : message == WM_POINTERUP ? LI_TOUCH_EVENT_UP :
                      message == WM_POINTERDOWN ? LI_TOUCH_EVENT_DOWN : buttonOnly ? LI_TOUCH_EVENT_BUTTON_ONLY :
                      touching ? LI_TOUCH_EVENT_MOVE : LI_TOUCH_EVENT_HOVER;
    if (!remote && (leaving || type == LI_TOUCH_EVENT_UP)) return false;
    if (!remote) native = (LiGetHostFeatureFlags() & LI_FF_PEN_TOUCH_EVENTS) != 0;
    remote = true;
    remoteId = id;
    if (native) {
        auto angles = penAngles(info);
        const float pressure = touching && (info.penMask & PEN_MASK_PRESSURE) ? qBound(0.f, info.pressure / 1024.f, 1.f) : 0.f;
        native = LiSendPenEvent(type, tool, uint8_t(buttons), x, y, pressure, 0, 0, angles.rotation, angles.tilt) != LI_ERR_UNSUPPORTED;
    }
    if (!native) {
        if (!leaving) LiSendMousePositionEvent(short(qRound(x * 32766)), short(qRound(y * 32766)), 32767, 32767);
        unsigned mask = touching ? (eraser ? 2u : 1u) : 0u;
        if (buttons & LI_PEN_BUTTON_PRIMARY) mask |= 2;
        if (buttons & LI_PEN_BUTTON_SECONDARY) mask |= 4;
        mouseButtons(leaving ? 0 : mask);
    }
    contact = touching && !leaving;
    lastPenButtons = leaving ? 0 : buttons;
    if (leaving) { remote = false; remoteId = 0; }
    return true;
}
