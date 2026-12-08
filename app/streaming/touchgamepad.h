#pragma once
#include <QHash>
#include <QImage>
#include <QSet>
#include <QVector>
#include "SDL_compat.h"

class TouchGamepad {
public:
    bool enable();
    void disable();
    bool enabled() const { return m_Device != nullptr; }
    void release();
    void beginEdit();
    bool editing() const { return m_Editing; }
    bool repeatingNavigation() const { return m_Editing && m_RepeatKey != SDLK_UNKNOWN; }
    void pollNavigation(QSize size, Uint32 now);
    bool containsControl(QPoint position, QSize window) const;
    bool handle(const SDL_Event& event, QSize window);
    QImage paint(QSize window) const;
    double pixelRatio = 1.;
    bool swapFaceButtons = false;
    int opacity = 90;
    bool dirty = true;
private:
    struct Control {
        QString label;
        QPointF center;
        double radius;
        int button;
        double aspect = 1.;
        bool defaultAnchor = true;
        bool operator==(const Control& other) const {
            return button == other.button && center == other.center && radius == other.radius && aspect == other.aspect && defaultAnchor == other.defaultAnchor;
        }
    };
    QVector<Control> defaults() const;
    void apply(int index, QPointF position, bool down, QSize size, Uint32 timestamp = 0);
    QRectF bounds(int index, QSize window) const;
    void editorAction(int action);
    QRectF focusBounds(int focus, QSize size) const;
    void moveFocus(int dx, int dy, QSize size);
    void stopRepeat();
    SDL_Keycode m_RepeatKey = SDLK_UNKNOWN;
    Sint16 m_NavX = 0, m_NavY = 0;
    SDL_JoystickID m_NavPad = -1;
    Uint32 m_NextRepeat = 0;
    void record(const QVector<Control>& previous);
    void changeBounds(int index, QRectF box, QSize size, bool align);
    QRectF scaledBounds(QRectF box, double factor, QSize size) const;
    int hitControl(QPointF pos, QSize size, int preferred, bool cycle) const;
    QVector<Control> m_GestureStart;
    QRectF m_GestureBox;
    QPointF m_Guides{-1,-1};
    bool m_GestureMoved = false, m_CycleTap = false;
    QVector<Control> m_Controls, m_Saved;
    QVector<QVector<Control>> m_Undo;
    QHash<SDL_FingerID,int> m_Pressed;
    QHash<int,SDL_FingerID> m_Slides;
    void updateSlide(SDL_FingerID id, int source, QPointF pos, QSize size, bool released);
    QHash<int,QPointF> m_StickOffset;
    QHash<int,Uint32> m_LastStickDown;
    QSet<int> m_ActiveSticks, m_DoubleClicks;
    SDL_Joystick* m_Device = nullptr;
    bool m_Editing = false, m_Resize = false;
    int m_Selected = 0, m_Focus = 0;
    bool m_Adjusting = false;
    QHash<SDL_FingerID,QPointF> m_EditContacts;
    double m_PinchSpan = 0;
    QPointF m_Start;
};
