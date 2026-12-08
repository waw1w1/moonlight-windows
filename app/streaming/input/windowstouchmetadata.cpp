#include "windowstouchmetadata.h"
#include <Limelight.h>
#include <SDL_timer.h>
#include <algorithm>
#include <cmath>
#include <vector>

void WindowsTouchMetadata::record(HWND window, Uint32 type, Uint32 id, POINT center, int width, int height,
                                  float pressure, uint16_t rotation)
{
    RECT client{};
    if (!GetClientRect(window, &client) || client.right <= 0 || client.bottom <= 0 || !ScreenToClient(window, &center))
        return;
    const Uint32 ticks = SDL_GetTicks();
    while (!samples.empty() && (ticks - samples.front().ticks > 200 || samples.size() >= 128))
        samples.pop_front();
    samples.push_back({ticks, type, id, float(center.x) / client.right, float(center.y) / client.bottom,
                       float(width), float(height), pressure, rotation});
}

void WindowsTouchMetadata::recordPointer(HWND window, UINT message, UINT32 id)
{
    if (message != WM_POINTERDOWN && message != WM_POINTERUP && message != WM_POINTERUPDATE) return;
    POINTER_TOUCH_INFO touch{};
    if (!GetPointerTouchInfo(id, &touch)) return;
    const bool hasArea = touch.touchMask & TOUCH_MASK_CONTACTAREA;
    record(window, message == WM_POINTERDOWN ? SDL_FINGERDOWN : message == WM_POINTERUP ? SDL_FINGERUP : SDL_FINGERMOTION,
           id, touch.pointerInfo.ptPixelLocation, hasArea ? touch.rcContact.right - touch.rcContact.left : 0,
           hasArea ? touch.rcContact.bottom - touch.rcContact.top : 0,
           touch.touchMask & TOUCH_MASK_PRESSURE ? float(touch.pressure) / 1024 : -1.f,
           touch.touchMask & TOUCH_MASK_ORIENTATION ? uint16_t((touch.orientation + 90) % 360) : LI_ROT_UNKNOWN);
}

void WindowsTouchMetadata::recordTouch(HWND window, WPARAM count, LPARAM input)
{
    const unsigned n = LOWORD(count);
    if (!n || n > 128) return;
    std::vector<TOUCHINPUT> touches(n);
    if (!GetTouchInputInfo(reinterpret_cast<HTOUCHINPUT>(input), n, touches.data(), sizeof(TOUCHINPUT))) return;
    // SDL owns the WM_TOUCH handle and still performs gesture and virtual gamepad routing.
    for (const auto& touch : touches) {
        if (!(touch.dwMask & TOUCHINPUTMASKF_CONTACTAREA) || (touch.dwFlags & TOUCHEVENTF_PEN)) continue;
        const auto flags = touch.dwFlags;
        record(window, flags & TOUCHEVENTF_DOWN ? SDL_FINGERDOWN : flags & TOUCHEVENTF_UP ? SDL_FINGERUP : SDL_FINGERMOTION,
               touch.dwID, {TOUCH_COORD_TO_PIXEL(touch.x), TOUCH_COORD_TO_PIXEL(touch.y)},
               TOUCH_COORD_TO_PIXEL(touch.cxContact), TOUCH_COORD_TO_PIXEL(touch.cyContact), -1, LI_ROT_UNKNOWN);
    }
}

bool WindowsTouchMetadata::take(const SDL_TouchFingerEvent& event, int videoWidth, int videoHeight,
                                float& pressure, float& major, float& minor, uint16_t& rotation)
{
    if (videoWidth <= 0 || videoHeight <= 0) return false;
    auto match = samples.end();
    bool ambiguous = false;
    for (auto it = samples.begin(); it != samples.end(); ++it) {
        if (it->type != event.type || SDL_GetTicks() - it->ticks > 200 ||
            std::abs(it->x - event.x) > .003f || std::abs(it->y - event.y) > .003f) continue;
        if (it->id == uint64_t(event.fingerId)) { match = it; ambiguous = false; break; }
        if (match != samples.end()) ambiguous = true;
        match = it;
    }
    if (match == samples.end() || ambiguous) return false;
    // Windows exposes an axis-aligned contact rectangle. Use its two screen spans
    // as an ellipse approximation in the same normalized video space as the point.
    const bool horizontal = match->width >= match->height;
    const float w = std::clamp(match->width / videoWidth, 0.f, 1.f);
    const float h = std::clamp(match->height / videoHeight, 0.f, 1.f);
    major = horizontal ? w : h;
    minor = horizontal ? h : w;
    rotation = match->rotation;
    if (match->pressure >= 0) pressure = std::clamp(match->pressure, 0.f, 1.f);
    samples.erase(match);
    return true;
}
