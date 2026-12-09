#include "input.h"

#include <Limelight.h>
#include "SDL_compat.h"

#include <QtMath>
#include <cmath>

// How long the mouse button will be pressed for a tap to click gesture
#define TAP_BUTTON_RELEASE_DELAY 100

// How long the fingers must be stationary to start a drag
#define DRAG_ACTIVATION_DELAY 650

// How far the finger can move before it cancels a drag or tap
#define DEAD_ZONE_DELTA 0.01f

void SdlInputHandler::handleRelativeFingerEvent(SDL_TouchFingerEvent* event)
{
    int fingerIndex = -1;

    // Observations on Windows 10: x and y appear to be relative to 0,0 of the window client area.
    // Although SDL documentation states they are 0.0 - 1.0 float values, they can actually be higher
    // or lower than those values as touch events continue for touches started within the client area that
    // leave the client area during a drag motion.
    // dx and dy are deltas from the last touch event, not the first touch down.

    // Determine the index of this finger using our list
    // of fingers that are currently active on screen.
    // This is also required to handle finger up which
    // where the finger will not be in SDL_GetTouchFinger()
    // anymore.
    if (event->type != SDL_FINGERDOWN) {
        for (int i = 0; i < MAX_FINGERS; i++) {
            if (event->fingerId == m_TouchDownEvent[i].fingerId) {
                fingerIndex = i;
                break;
            }
        }
    }
    else {
        // Resolve the new finger by determining the ID of each
        // finger on the display.
        int numTouchFingers = SDL_GetNumTouchFingers(event->touchId);
        for (int i = 0; i < numTouchFingers; i++) {
            SDL_Finger* finger = SDL_GetTouchFinger(event->touchId, i);
            SDL_assert(finger != nullptr);
            if (finger != nullptr) {
                if (finger->id == event->fingerId) {
                    fingerIndex = i;
                    break;
                }
            }
        }
    }

    if (fingerIndex < 0 || fingerIndex >= MAX_FINGERS) {
        // Too many fingers
        return;
    }

    // Track normalized positions by finger ID. Once a two-finger gesture is
    // classified, keep its axis until lift so a pinch cannot also scroll.
    int count = SDL_GetNumTouchFingers(event->touchId);
    if (event->type == SDL_FINGERDOWN || event->type == SDL_FINGERMOTION)
        m_FingerPosition[fingerIndex] = QPointF(event->x, event->y);
    if (count == 2 && event->type != SDL_FINGERUP) {
        QPointF center = (m_FingerPosition[0] + m_FingerPosition[1]) / 2;
        auto delta = m_FingerPosition[0] - m_FingerPosition[1];
        double span = std::hypot(delta.x(), delta.y());
        if (event->type == SDL_FINGERDOWN) {
            m_Gesture = GesturePending;
            m_GestureCenter = center;
            m_GestureSpan = span;
            m_WheelRemainder = 0;
        }
        else {
            auto travel = center - m_GestureCenter;
            double distance = std::max(std::abs(travel.x()), std::abs(travel.y()));
            double spread = span - m_GestureSpan;
            if (m_Gesture == GesturePending) {
                if (std::abs(spread) > 1.5 * distance && std::abs(spread) >= 0.055) m_Gesture = GestureZoom;
                else if (distance > 0.012 && std::abs(spread) <= 1.5 * distance)
                    m_Gesture = std::abs(travel.y()) >= std::abs(travel.x()) ? GestureVertical : GestureHorizontal;
            }
            if (m_Gesture != GesturePending) {
                m_DragDeadline = 0;
                for (auto& touch : m_TouchDownEvent) touch.timestamp = 0;
                if (m_DragButton) {
                    LiSendMouseButtonEvent(BUTTON_ACTION_RELEASE, m_DragButton);
                    m_DragButton = 0;
                }
                if (m_Gesture == GestureZoom) {
                    int steps = static_cast<int>(spread / 0.055);
                    if (steps) {
                        auto keys = SDL_GetModState();
                        char mods = ((keys & KMOD_ALT) ? MODIFIER_ALT : 0) |
                                    ((keys & KMOD_SHIFT) ? MODIFIER_SHIFT : 0) |
                                    ((keys & KMOD_GUI) ? MODIFIER_META : 0);
                        if (!(keys & KMOD_CTRL)) LiSendKeyboardEvent(0x80A2, KEY_ACTION_DOWN, mods | MODIFIER_CTRL);
                        LiSendScrollEvent(static_cast<signed char>(qBound(-3, steps, 3)));
                        if (!(keys & KMOD_CTRL)) LiSendKeyboardEvent(0x80A2, KEY_ACTION_UP, mods);
                        m_GestureSpan += steps * 0.055;
                    }
                }
                else {
                    m_WheelRemainder += (m_Gesture == GestureVertical ? travel.y() : travel.x()) * 1440;
                    auto amount = static_cast<short>(m_WheelRemainder);
                    m_WheelRemainder -= amount;
                    if (amount && m_Gesture == GestureVertical) LiSendHighResScrollEvent(amount);
                    else if (amount) LiSendHighResHScrollEvent(amount);
                    m_GestureCenter = center;
                }
                return;
            }
        }
    }

    // Handle cursor motion based on the position of the
    // primary finger on screen
    if (fingerIndex == 0 && count < 2) {
        // The event x and y values are relative to our window width
        // and height. However, we want to scale them to be relative
        // to the host resolution. Fortunately this is easy since we
        // already have normalized values. We'll just multiply them
        // by the stream dimensions to get real X and Y values rather
        // than the client window dimensions.
        short deltaX = static_cast<short>(event->dx * m_StreamWidth);
        short deltaY = static_cast<short>(event->dy * m_StreamHeight);
        if (deltaX != 0 || deltaY != 0) {
            LiSendMouseMoveEvent(deltaX, deltaY);
        }
    }

    // Start a drag timer when primary or secondary
    // fingers go down
    if (event->type == SDL_FINGERDOWN &&
            (fingerIndex == 0 || fingerIndex == 1)) {
        m_DragDeadline = LiGetMillis() + DRAG_ACTIVATION_DELAY;
    }

    if (event->type == SDL_FINGERMOTION) {
        // If it's outside the deadzone delta, cancel drags and taps
        if (qSqrt(qPow(event->x - m_TouchDownEvent[fingerIndex].x, 2) +
                  qPow(event->y - m_TouchDownEvent[fingerIndex].y, 2)) > DEAD_ZONE_DELTA) {
            m_DragDeadline = 0;

            // This effectively cancels the tap logic below
            m_TouchDownEvent[fingerIndex].timestamp = 0;
        }
    }

    if (event->type == SDL_FINGERUP) {
        // Cancel the drag timer on finger up
        m_DragDeadline = 0;

        // Release any drag
        if (m_DragButton != 0) {
            LiSendMouseButtonEvent(BUTTON_ACTION_RELEASE, m_DragButton);
            m_DragButton = 0;
        }
        // 2 finger tap
        else if (m_TouchDownEvent[1].timestamp && event->timestamp - m_TouchDownEvent[1].timestamp < 250) {
            // Zero timestamp of the primary finger to ensure we won't
            // generate a left click if the primary finger comes up soon.
            m_TouchDownEvent[0].timestamp = 0;

            // Press down the right mouse button
            LiSendMouseButtonEvent(BUTTON_ACTION_PRESS, BUTTON_RIGHT);

            // Queue a timer to release it in 100 ms
            m_RightButtonReleaseDeadline = LiGetMillis() + TAP_BUTTON_RELEASE_DELAY;
        }
        // 1 finger tap
        else if (m_TouchDownEvent[0].timestamp && event->timestamp - m_TouchDownEvent[0].timestamp < 250) {
            // Press down the left mouse button
            LiSendMouseButtonEvent(BUTTON_ACTION_PRESS, BUTTON_LEFT);

            // Queue a timer to release it in 100 ms
            m_LeftButtonReleaseDeadline = LiGetMillis() + TAP_BUTTON_RELEASE_DELAY;
        }
    }

    m_NumFingersDown = SDL_GetNumTouchFingers(event->touchId);

    if (event->type == SDL_FINGERDOWN) {
        m_TouchDownEvent[fingerIndex] = *event;
    }
    else if (event->type == SDL_FINGERUP) {
        m_TouchDownEvent[fingerIndex] = {};
    }
}
