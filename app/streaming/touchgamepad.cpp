#include "touchgamepad.h"
#include <QCoreApplication>
#include <QPainter>
#include <QLineF>
#include <QSettings>
#include <cmath>
#include <limits>

namespace {
enum { LeftStick = -1, RightStick = -2, LeftTrigger = -3, RightTrigger = -4, Dpad = -5 };
QString editorLabel(int index) {
    const char* labels[] = { "Move", "Resize", "Undo", "Defaults", "Cancel", "Save" };
    return QCoreApplication::translate("TouchGamepad", labels[index]);
}
}

QVector<TouchGamepad::Control> TouchGamepad::defaults() const {
    // Android's default layout is specified on a 128 by 72 landscape grid.
    return {
        {"", {19./128,17./72}, 13./72, LeftStick}, {"", {111./128,55./72}, 13./72, RightStick},
        {"A", {111./128,26./72}, 5./72, SDL_CONTROLLER_BUTTON_A},
        {"B", {121./128,16./72}, 5./72, SDL_CONTROLLER_BUTTON_B},
        {"X", {101./128,16./72}, 5./72, SDL_CONTROLLER_BUTTON_X},
        {"Y", {111./128,6./72}, 5./72, SDL_CONTROLLER_BUTTON_Y},
        {"", {19./128,56./72}, 15./72, Dpad},
        {"LB", {30./128,35.5/72}, 4.5/72, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 12./9},
        {"RB", {98./128,35.5/72}, 4.5/72, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, 12./9},
        {"LT", {7./128,35.5/72}, 4.5/72, LeftTrigger, 12./9},
        {"RT", {121./128,35.5/72}, 4.5/72, RightTrigger, 12./9},
        {"L3", {7./128,64.5/72}, 4.5/72, SDL_CONTROLLER_BUTTON_LEFTSTICK, 12./9},
        {"R3", {121./128,64.5/72}, 4.5/72, SDL_CONTROLLER_BUTTON_RIGHTSTICK, 12./9},
        {"BACK", {40./128,67.5/72}, 3.5/72, SDL_CONTROLLER_BUTTON_BACK, 12./7},
        {"START", {89./128,67.5/72}, 3.5/72, SDL_CONTROLLER_BUTTON_START, 12./7},
        {"GUIDE", {64.5/128,67.5/72}, 3.5/72, SDL_CONTROLLER_BUTTON_GUIDE, 12./7}
    };
}

bool TouchGamepad::enable() {
    if (enabled()) return true;
    SDL_VirtualJoystickDesc desc{};
    desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    desc.naxes = SDL_CONTROLLER_AXIS_MAX;
    desc.nbuttons = SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 1;
    desc.axis_mask = (1u << desc.naxes) - 1;
    desc.button_mask = (1u << desc.nbuttons) - 1;
    desc.name = "Moonbeam Touch Gamepad";
    int index = SDL_JoystickAttachVirtualEx(&desc);
    if (index < 0) return false;
    m_Device = SDL_JoystickOpen(index);
    if (!m_Device) { SDL_JoystickDetachVirtual(index); return false; }
    SDL_JoystickSetVirtualAxis(m_Device, SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_MIN_SINT16);
    SDL_JoystickSetVirtualAxis(m_Device, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, SDL_MIN_SINT16);
    m_LastStickDown.clear();
    m_DoubleClicks.clear();
    m_ActiveSticks.clear();
    m_StickOffset.clear();
    m_Controls = defaults();
    QSettings settings;
    opacity = qBound(0, settings.value("touchGamepadOpacity", 90).toInt(), 100);
    const bool sticksOnly = settings.value("onlyStickButtons", false).toBool();
    const bool guide = settings.value("showGuideButton", true).toBool();
    for (int i = m_Controls.size()-1; i >= 0; --i) {
        int button = m_Controls[i].button;
        const bool stickButton = button == SDL_CONTROLLER_BUTTON_LEFTSTICK || button == SDL_CONTROLLER_BUTTON_RIGHTSTICK;
        if (button == SDL_CONTROLLER_BUTTON_GUIDE ? !guide : stickButton != sticksOnly)
            m_Controls.removeAt(i);
    }
    settings.beginGroup("touchGamepadLayout");
    for (auto& c : m_Controls) {
        QString key = QString::number(c.button);
        c.defaultAnchor = settings.value(key + "/defaultAnchor", !settings.contains(key + "/center")).toBool();
        auto pos = settings.value(key + "/center", c.center).toPointF();
        c.center = {qBound(0., pos.x(), 1.), qBound(0., pos.y(), 1.)};
        const double radius = settings.value(key + "/radius", c.radius).toDouble();
        const double aspect = settings.value(key + "/aspect", c.aspect).toDouble();
        if (std::isfinite(radius) && radius > 0) c.radius = radius;
        if (std::isfinite(aspect) && aspect > 0) c.aspect = aspect;
    }
    dirty = true;
    return true;
}

void TouchGamepad::disable() {
    if (!m_Device) return;
    release();
    auto id = SDL_JoystickInstanceID(m_Device);
    SDL_JoystickClose(m_Device);
    m_Device = nullptr;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_JoystickGetDeviceInstanceID(i) == id) { SDL_JoystickDetachVirtual(i); break; }
    }
    m_Editing = false;
    dirty = true;
}

QRectF TouchGamepad::bounds(int index, QSize window) const {
    const auto& c = m_Controls[index];
    double r = qMin(window.width(), window.height()) * c.radius;
    double rx = qMin(window.width()/2., r*c.aspect);
    r = qMin(window.height()/2., r);
    double x = c.center.x()*window.width();
    if (c.defaultAnchor) {
        const double landscape = window.height()*16./9.;
        const double side = c.button==SDL_CONTROLLER_BUTTON_GUIDE ? .5 : c.center.x()>.5 ? 1. : 0.;
        x = landscape*c.center.x() + (window.width()-landscape)*side;
    }
    QPointF origin(qBound(rx, x, window.width() - rx),
                   qBound(r, c.center.y() * window.height(), window.height() - r));
    return QRectF(origin - QPointF(rx,r), QSizeF(2*rx,2*r));
}

void TouchGamepad::apply(int index, QPointF pos, bool down, QSize size, Uint32 timestamp) {
    int button = m_Controls[index].button;
    if (button >= 0) SDL_JoystickSetVirtualButton(m_Device, button, down);
    else if (button == Dpad) {
        auto box = bounds(index,size);
        const auto point = pos - box.topLeft();
        SDL_JoystickSetVirtualButton(m_Device, SDL_CONTROLLER_BUTTON_DPAD_LEFT, down && point.x() < box.width()*.33);
        SDL_JoystickSetVirtualButton(m_Device, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, down && point.x() > box.width()*.66);
        SDL_JoystickSetVirtualButton(m_Device, SDL_CONTROLLER_BUTTON_DPAD_UP, down && point.y() < box.height()*.33);
        SDL_JoystickSetVirtualButton(m_Device, SDL_CONTROLLER_BUTTON_DPAD_DOWN, down && point.y() > box.height()*.66);
    }
    else if (button == LeftTrigger || button == RightTrigger)
        SDL_JoystickSetVirtualAxis(m_Device, button == LeftTrigger ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT,
                                   down ? SDL_MAX_SINT16 : SDL_MIN_SINT16);
    else {
        auto box = bounds(index, size);
        const double radius = qMin(box.width(),box.height())/2.;
        const double travel = qMax(1.,radius*.8-2*int(size.height()*.004));
        QPointF delta = down ? (pos - box.center()) / travel : QPointF();
        delta /= qMax(1., std::hypot(delta.x(), delta.y()));
        m_StickOffset[index] = delta;
        if (down && !m_ActiveSticks.contains(index)) {
            if (timestamp-m_LastStickDown.value(index)>150 || QLineF(pos,box.center()).length()>radius*.30)
                m_ActiveSticks.insert(index);
            else return;
        }
        if (!down) m_ActiveSticks.remove(index);
        if (!down) SDL_JoystickSetVirtualButton(m_Device, button == LeftStick ? SDL_CONTROLLER_BUTTON_LEFTSTICK : SDL_CONTROLLER_BUTTON_RIGHTSTICK, 0);
        int axis = button == LeftStick ? SDL_CONTROLLER_AXIS_LEFTX : SDL_CONTROLLER_AXIS_RIGHTX;
        SDL_JoystickSetVirtualAxis(m_Device, axis, qRound(delta.x()*32767));
        SDL_JoystickSetVirtualAxis(m_Device, axis+1, qRound(delta.y()*32767));
    }
}

void TouchGamepad::updateSlide(SDL_FingerID id, int source, QPointF pos, QSize size, bool released) {
    auto sharedLayer = [](int button) {
        return button != LeftStick && button != RightStick && button != Dpad &&
               button != SDL_CONTROLLER_BUTTON_START && button != SDL_CONTROLLER_BUTTON_BACK;
    };
    if (!sharedLayer(m_Controls[source].button)) return;
    for (int i=0; i<m_Controls.size(); ++i) {
        if (i==source || !sharedLayer(m_Controls[i].button) || m_Pressed.values().contains(i)) continue;
        const bool inside=!released && bounds(i,size).contains(pos);
        if (inside && !m_Slides.contains(i)) {
            m_Slides.insert(i,id); apply(i,pos,true,size); dirty=true;
        } else if (!inside && m_Slides.contains(i) && m_Slides.value(i)==id) {
            m_Slides.remove(i); apply(i,pos,false,size); dirty=true;
        }
    }
}

void TouchGamepad::record(const QVector<Control>& previous) {
    if (previous == m_Controls) return;
    if (m_Undo.size() == 40) m_Undo.removeFirst();
    m_Undo.append(previous);
}

QRectF TouchGamepad::scaledBounds(QRectF box, double factor, QSize size) const {
    const double minimum = qMax(qMin(24*pixelRatio, double(size.width())) / box.width(),
                                qMin(24*pixelRatio, double(size.height())) / box.height());
    const double maximum = qMin(size.width()/box.width(), size.height()/box.height());
    const auto center = box.center();
    box.setSize(box.size() * qBound(qMin(minimum, maximum), factor, maximum));
    box.moveCenter(center);
    return box;
}

void TouchGamepad::changeBounds(int index, QRectF box, QSize size, bool align) {
    auto constrain = [&](QRectF rect) {
        const auto center = rect.center();
        rect.setSize({qBound(qMin(24*pixelRatio, double(size.width())), double(qRound(rect.width())), double(size.width())),
                      qBound(qMin(24*pixelRatio, double(size.height())), double(qRound(rect.height())), double(size.height()))});
        rect.moveCenter(center);
        rect.moveTopLeft({qBound(0., double(qRound(rect.x())), size.width()-rect.width()),
                          qBound(0., double(qRound(rect.y())), size.height()-rect.height())});
        return rect;
    };
    box = constrain(box);
    m_Guides = {-1,-1};
    if (align) {
        QVector<double> xs{0., size.width()/2., double(size.width())}, ys{0.,size.height()/2.,double(size.height())};
        for (int i=0;i<m_Controls.size();++i) {
            if (i == index) continue;
            const auto other = bounds(i,size);
            xs << other.left() << other.center().x() << other.right();
            ys << other.top() << other.center().y() << other.bottom();
        }
        auto snap = [&](std::initializer_list<double> edges, const QVector<double>& lines, double& guide) {
            double nearest = 7*pixelRatio, delta = 0;
            for (double edge : edges) for (double line : lines) {
                const auto gap = line-edge;
                if (std::abs(gap)<nearest) { nearest=std::abs(gap); delta=gap; guide=line; }
            }
            return delta;
        };
        double gx=-1, gy=-1;
        box.translate(snap({box.left(),box.center().x(),box.right()},xs,gx),
                      snap({box.top(),box.center().y(),box.bottom()},ys,gy));
        const auto aligned=constrain(box);
        m_Guides={std::abs(aligned.x()-box.x())<1 ? gx : -1, std::abs(aligned.y()-box.y())<1 ? gy : -1};
        box=aligned;
    }
    auto& c=m_Controls[index];
    if (bounds(index,size)==box) return;
    c.defaultAnchor=false;
    c.center={box.center().x()/size.width(),box.center().y()/size.height()};
    c.radius=box.height()/(2*qMin(size.width(),size.height()));
    c.aspect=box.width()/box.height();
}

int TouchGamepad::hitControl(QPointF pos, QSize size, int preferred, bool cycle) const {
    QVector<int> hits;
    for (int i=m_Controls.size()-1;i>=0;--i) if (bounds(i,size).contains(pos)) hits.append(i);
    if (hits.isEmpty()) return -1;
    const int at=hits.indexOf(preferred);
    return at<0 ? hits.first() : hits[(at+int(cycle))%hits.size()];
}

QRectF TouchGamepad::focusBounds(int focus, QSize size) const {
    if (focus>=6) return bounds(focus-6,size);
    const double gap=4*pixelRatio, margin=qMin(16*pixelRatio,size.width()*.05);
    const int columns=qBound(1,int((size.width()-2*margin+gap)/(76*pixelRatio+gap)),6);
    const double w=qMin(76*pixelRatio,(size.width()-2*margin-gap*(columns-1))/columns);
    const int n=qMin(columns,6-(focus/columns)*columns);
    return QRectF((size.width()-n*w-(n-1)*gap)/2+(focus%columns)*(w+gap),
                  12*pixelRatio+(focus/columns)*(48*pixelRatio+gap),w,48*pixelRatio);
}

void TouchGamepad::moveFocus(int dx, int dy, QSize size) {
    const auto a=focusBounds(m_Focus,size);
    int best=-1, rank=3;
    double score=std::numeric_limits<double>::max();
    for (int i=0;i<6+m_Controls.size();++i) {
        if (i==m_Focus || (i==2 && m_Undo.isEmpty())) continue;
        const auto b=focusBounds(i,size);
        auto d=b.center()-a.center();
        const double along=d.x()*dx+d.y()*dy, across=std::abs(d.x()*dy+d.y()*dx);
        if (along<=4*pixelRatio) continue;
        const bool lined=dx ? b.top()<a.bottom() && b.bottom()>a.top() : b.left()<a.right() && b.right()>a.left();
        const int priority=lined ? 0 : across<=along*1.25 ? 1 : 2;
        const double distance=along+across*2.2;
        if ((!dy && priority==2) || priority>rank || (priority==rank && distance>=score)) continue;
        rank=priority; score=distance; best=i;
    }
    if (best>=0) m_Focus=best;
}

void TouchGamepad::stopRepeat() {
    m_RepeatKey=SDLK_UNKNOWN;
    m_NavX=m_NavY=0;
    m_NavPad=-1;
}

void TouchGamepad::pollNavigation(QSize size, Uint32 now) {
    if (!repeatingNavigation() || !SDL_TICKS_PASSED(now,m_NextRepeat)) return;
    m_NextRepeat=now+130;
    SDL_Event key{}; key.type=SDL_KEYDOWN; key.key.keysym.sym=m_RepeatKey;
    handle(key,size);
}

void TouchGamepad::release() {
    if (!m_Editing)
        for (int index : std::as_const(m_Pressed)) apply(index, {}, false, {1,1});
    if (!m_GestureStart.isEmpty()) record(m_GestureStart);
    m_GestureStart.clear();
    m_Guides = {-1,-1};
    for (int i : m_Slides.keys()) apply(i,{},false,{1,1});
    m_Slides.clear();
    m_Pressed.clear();
    m_EditContacts.clear();
    m_PinchSpan = 0;
    dirty = true;
}

void TouchGamepad::beginEdit() {
    stopRepeat();
    release();
    m_Saved = m_Controls;
    m_Undo.clear();
    m_Editing = true;
    m_Focus = 0;
    m_Adjusting = false;
    m_Resize = false;
}

void TouchGamepad::editorAction(int action) {
    release();
    switch (action) {
    case 0: case 1: m_Resize = action == 1; break;
    case 2: if (!m_Undo.isEmpty()) m_Controls = m_Undo.takeLast(); break;
    case 3: {
        const auto previous = m_Controls;
        for (const auto& reference : defaults())
            for (auto& control : m_Controls)
                if (control.button == reference.button) control = reference;
        record(previous);
        break;
    }
    case 4: m_Controls = m_Saved; m_Editing = false; break;
    case 5: {
        QSettings settings;
        settings.beginGroup("touchGamepadLayout");
        for (const auto& c : m_Controls) {
            QString key = QString::number(c.button);
            settings.setValue(key + "/center", c.center);
            settings.setValue(key + "/radius", c.radius);
            settings.setValue(key + "/aspect", c.aspect);
            settings.setValue(key + "/defaultAnchor", c.defaultAnchor);
        }
        m_Editing = false;
        break;
    }
    }
    dirty = true;
}

bool TouchGamepad::containsControl(QPoint position, QSize window) const
{
    if (!enabled()) return false;
    for (int i = 0; i < m_Controls.size(); ++i)
        if (bounds(i, window).contains(position)) return true;
    return false;
}

bool TouchGamepad::handle(const SDL_Event& e, QSize size) {
    if (!enabled() || size.isEmpty()) return false;
    if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) { stopRepeat(); release(); return false; }
    if (e.type == SDL_CONTROLLERDEVICEREMOVED && e.cdevice.which==m_NavPad) stopRepeat();
    if (m_Editing && e.type == SDL_CONTROLLERAXISMOTION) {
        if (e.caxis.axis!=SDL_CONTROLLER_AXIS_LEFTX && e.caxis.axis!=SDL_CONTROLLER_AXIS_LEFTY) return true;
        if (m_NavPad!=e.caxis.which) stopRepeat();
        m_NavPad=e.caxis.which;
        (e.caxis.axis==SDL_CONTROLLER_AXIS_LEFTX ? m_NavX : m_NavY)=e.caxis.value;
        const int x=std::abs(int(m_NavX)), y=std::abs(int(m_NavY));
        const SDL_Keycode nav=qMax(x,y)<.55*32767 ? SDLK_UNKNOWN :
            x>=y ? (m_NavX<0 ? SDLK_LEFT : SDLK_RIGHT) : (m_NavY<0 ? SDLK_UP : SDLK_DOWN);
        if (nav!=m_RepeatKey) {
            m_RepeatKey=nav;
            if (nav!=SDLK_UNKNOWN) {
                SDL_Event key{}; key.type=SDL_KEYDOWN; key.key.keysym.sym=nav; handle(key,size);
                m_NextRepeat=e.caxis.timestamp+340;
            }
        }
        return true;
    }
    if (m_Editing && (e.type == SDL_KEYDOWN || e.type == SDL_CONTROLLERBUTTONDOWN)) {
        SDL_Keycode key = e.type == SDL_KEYDOWN ? e.key.keysym.sym : SDLK_UNKNOWN;
        if (e.type == SDL_CONTROLLERBUTTONDOWN) {
            switch (e.cbutton.button) {
            case SDL_CONTROLLER_BUTTON_A: key = SDLK_RETURN; break;
            case SDL_CONTROLLER_BUTTON_B: key = SDLK_ESCAPE; break;
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT: key = SDLK_LEFT; break;
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: key = SDLK_RIGHT; break;
            case SDL_CONTROLLER_BUTTON_DPAD_UP: key = SDLK_UP; break;
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN: key = SDLK_DOWN; break;
            case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: editorAction(0); return true;
            case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: editorAction(1); return true;
            }
        }
        if (key == SDLK_z && e.type == SDL_KEYDOWN && (e.key.keysym.mod & (KMOD_CTRL|KMOD_GUI))) {
            if (!e.key.repeat) editorAction(2);
        } else if (e.type == SDL_KEYDOWN && e.key.repeat && key != SDLK_LEFT && key != SDLK_RIGHT && key != SDLK_UP && key != SDLK_DOWN) {
            return true;
        } else if (key == SDLK_ESCAPE) {
            if (m_Adjusting) m_Adjusting = false;
            else editorAction(4);
        } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) {
            if (m_Focus < 6) editorAction(m_Focus);
            else {
                m_Adjusting = !m_Adjusting;

            }
        } else {
            int dx = int(key == SDLK_RIGHT) - int(key == SDLK_LEFT);
            int dy = int(key == SDLK_DOWN) - int(key == SDLK_UP);
            if (!dx && !dy && key != SDLK_TAB) return true;
            if (m_Adjusting) {
                if (dx || dy) {
                    const auto previous = m_Controls;
                    auto box=bounds(m_Selected,size);
                    const auto center=box.center();
                    if (m_Resize) {
                        box.setSize(box.size()+QSizeF(dx*4*pixelRatio,dy*4*pixelRatio));
                        box.moveCenter(center);
                    } else box.translate(dx*4*pixelRatio,dy*4*pixelRatio);
                    changeBounds(m_Selected,box,size,false);
                    record(previous);
                }
            } else {
                int count = int(m_Controls.size()) + 6;
                if (key==SDLK_TAB) {
                    const int dir=(e.key.keysym.mod & KMOD_SHIFT) ? -1 : 1;
                    do { m_Focus=(m_Focus+dir+count)%count; } while (m_Focus==2 && m_Undo.isEmpty());
                } else moveFocus(dx,dy,size);
                if (m_Focus >= 6) m_Selected = m_Focus - 6;
            }
        }
        dirty = true;
        return true;
    }
    if (m_Editing && e.type == SDL_MOUSEWHEEL) {
        int x, y;
        SDL_GetMouseState(&x,&y);
        for (int i=m_Controls.size()-1; i>=0; --i) {
            if (!bounds(i,size).contains(QPoint(x,y))) continue;
            const auto previous = m_Controls;
            changeBounds(i,scaledBounds(bounds(i,size),std::pow(1.1,e.wheel.preciseY),size),size,false);
            record(previous);
            m_Selected = i; m_Focus = i+6; dirty = true;
            break;
        }
        return true;
    }
    bool touch = e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP;
    bool mouse = m_Editing && (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONUP);
    if (!touch && !mouse) return false;
    if (mouse && (e.type == SDL_MOUSEMOTION ? e.motion.which : e.button.which) == SDL_TOUCH_MOUSEID) return true;
    auto id = touch ? e.tfinger.fingerId : SDL_FingerID(-2);
    QPointF pos = touch ? QPointF(e.tfinger.x * size.width(), e.tfinger.y * size.height()) :
                  e.type == SDL_MOUSEMOTION ? QPointF(e.motion.x,e.motion.y) : QPointF(e.button.x,e.button.y);
    bool down = e.type == SDL_FINGERDOWN || e.type == SDL_MOUSEBUTTONDOWN;
    bool up = e.type == SDL_FINGERUP || e.type == SDL_MOUSEBUTTONUP;
    if (m_Editing && touch && !m_Pressed.isEmpty()) {
        if (!up && !m_EditContacts.contains(id) && m_EditContacts.size() >= 2) return true;
        if (!up) m_EditContacts[id] = pos;
        if (m_EditContacts.size() == 2) {
            if (up) {
                m_EditContacts.remove(id);
                m_Pressed.remove(id);
                if (!m_EditContacts.isEmpty()) {
                    const auto remaining = m_EditContacts.constBegin();
                    m_Pressed[remaining.key()] = m_Selected;
                    m_Start = remaining.value();
                    m_GestureBox = bounds(m_Selected,size);
                }
                m_PinchSpan = 0;
            } else {
                auto it = m_EditContacts.constBegin();
                QPointF first = it.value(), second = (++it).value();
                const QPointF center = (first + second)/2;
                const double span = QLineF(first,second).length();
                if (m_PinchSpan <= 0) {
                    m_PinchSpan = qMax(1.,span); m_Start = center;
                    m_GestureBox = bounds(m_Selected,size);
                }
                m_GestureMoved = true;
                changeBounds(m_Selected, scaledBounds(m_GestureBox,span/m_PinchSpan,size).translated(center-m_Start), size,true);
            }
            dirty = true;
            return true;
        }
        if (up) m_EditContacts.remove(id);
    }
    if (down) {
        if (m_Editing) for (int i=0;i<6;++i) {
            if (focusBounds(i,size).contains(pos)) { editorAction(i); return true; }
        }
        int target = hitControl(pos,size,m_Editing && m_Focus>=6 ? m_Selected : -1,false);
        if (!m_Editing && target>=0 && (m_Controls[target].button==LeftStick || m_Controls[target].button==RightStick)) {
            const auto box=bounds(target,size);
            if (QLineF(pos,box.center()).length()>qMin(box.width(),box.height())/2.-2*int(size.height()*.004)) return false;
        }
        if (target>=0) {
            int i=target;
            if (m_Pressed.values().contains(i) || (m_Editing && !m_Pressed.isEmpty())) return true;
            m_Slides.remove(i);
            m_Pressed.insert(id,i);
            if (m_Editing) {
                if (touch) m_EditContacts[id] = pos;
                m_CycleTap = m_Focus == i+6; m_GestureMoved = false;
                m_Selected = i; m_Focus = i+6; m_Start = pos; m_GestureBox = bounds(i,size); m_GestureStart = m_Controls;
            } else {
                int button = m_Controls[i].button;
                if (button == LeftStick || button == RightStick) {
                    Uint32 now = e.tfinger.timestamp;
                    if (m_LastStickDown.contains(i) && !m_DoubleClicks.contains(i) && now-m_LastStickDown[i] <= 350) {
                        m_DoubleClicks.insert(i);
                        SDL_JoystickSetVirtualButton(m_Device, button == LeftStick ? SDL_CONTROLLER_BUTTON_LEFTSTICK : SDL_CONTROLLER_BUTTON_RIGHTSTICK, 1);
                    } else m_DoubleClicks.remove(i);
                    m_LastStickDown[i] = now;
                }
                apply(i,pos,true,size,e.tfinger.timestamp);
            }
            dirty = true;
            return true;
        }
    } else if (m_Pressed.contains(id)) {
        int i = m_Pressed[id];
        if (m_Editing) {
            auto delta = pos - m_Start;
            if (QLineF(QPointF(),delta).length()>3*pixelRatio) m_GestureMoved=true;
            if (m_GestureMoved) {
                const double zoom = 1 + 2*(delta.x()+delta.y())/(m_GestureBox.width()+m_GestureBox.height());
                changeBounds(i,m_Resize ? scaledBounds(m_GestureBox,zoom,size) : m_GestureBox.translated(delta),size,true);
            }
            if (up) {
                if (!m_GestureMoved && m_CycleTap) {
                    int next=hitControl(pos,size,i,true);
                    if (next>=0) {m_Selected=next; m_Focus=next+6;}
                }
                record(m_GestureStart); m_GestureStart.clear(); m_Guides={-1,-1};
            }
        } else {
            updateSlide(id,i,pos,size,up);
            apply(i,pos,!up,size,e.tfinger.timestamp);
        }
        if (up) m_Pressed.remove(id);
        dirty = dirty || up || m_Editing || m_Controls[i].button == LeftStick || m_Controls[i].button == RightStick;
        return true;
    }
    return m_Editing;
}

QImage TouchGamepad::paint(QSize size) const {
    // Keep uploads bounded on high-DPI and 4K displays. The renderer stretches
    // this transparent layer across the same viewport used for hit testing.
    auto pixels = size.scaled({960,960}, Qt::KeepAspectRatio);
    QImage image(pixels,QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.scale(double(pixels.width())/size.width(), double(pixels.height())/size.height());
    p.setRenderHint(QPainter::Antialiasing);
    if (m_Editing) {
        p.fillRect(QRect(QPoint(),size),QColor(4,6,11,163));
        p.setPen(QPen(QColor(255,255,255,26),pixelRatio));
        for (double x=24*pixelRatio;x<size.width();x+=24*pixelRatio) p.drawLine(QPointF(x,0),QPointF(x,size.height()));
        for (double y=24*pixelRatio;y<size.height();y+=24*pixelRatio) p.drawLine(QPointF(0,y),QPointF(size.width(),y));
    }
    p.setOpacity(m_Editing ? 1. : opacity/100.);
    for (int i=0; i<m_Controls.size(); ++i) {
        auto box = bounds(i,size);
        bool selected = m_Editing ? i+6 == m_Focus : (m_Pressed.values().contains(i) || m_Slides.contains(i));
        QLinearGradient glass(box.topLeft(), box.bottomLeft()+QPointF(box.width()*.25,0));
        glass.setColorAt(0, QColor(255,255,255,153));
        glass.setColorAt(.28, QColor(234,246,255,36));
        glass.setColorAt(.78, QColor(66,96,121,48));
        glass.setColorAt(1, QColor(244,253,255,120));
        p.setBrush(glass);
        p.setPen(QPen(selected ? QColor(111,173,218,240) : QColor(217,232,244,240), selected ? 3 : 2));
        p.drawEllipse(box.adjusted(2,2,-2,-2));
        int button = m_Controls[i].button;
        p.setBrush(Qt::NoBrush);
        if (button == LeftStick || button == RightStick) {
            double r = qMin(box.width(),box.height())/2.;
            p.drawEllipse(box.center(),r*.30,r*.30);
            p.drawEllipse(box.center()+m_StickOffset.value(i)*qMax(1.,r*.8-2*int(size.height()*.004)),r*.20,r*.20);
        } else if (button == Dpad) {
            for (QPointF v : {QPointF(0,-1),QPointF(1,0),QPointF(0,1),QPointF(-1,0)}) {
                double side = box.width()/3.;
                QPointF center = box.center()+v*side;
                p.drawRect(QRectF(center-QPointF(side/2,side/2),QSizeF(side,side)));
            }
        }
        QFont font = p.font(); font.setPixelSize(qMax(9,qRound(box.height()*.34))); p.setFont(font);
        QString label=m_Controls[i].label;
        if (swapFaceButtons && button>=SDL_CONTROLLER_BUTTON_A && button<=SDL_CONTROLLER_BUTTON_Y)
            label = QStringLiteral("BAYX").mid(button,1);
        p.drawText(box, Qt::AlignCenter,label);
    }
    if (m_Editing) {
        p.setPen(QPen(QColor(132,210,230,210),pixelRatio));
        if (m_Guides.x()>=0) p.drawLine(QPointF(m_Guides.x(),0),QPointF(m_Guides.x(),size.height()));
        if (m_Guides.y()>=0) p.drawLine(QPointF(0,m_Guides.y()),QPointF(size.width(),m_Guides.y()));
        int h = qRound(48*pixelRatio);
        QFont font = p.font(); font.setPixelSize(qMax(10,h/3)); p.setFont(font);
        for (int i=0;i<6;++i) {
            QRectF box=focusBounds(i,size);
            p.setOpacity(i==2 && m_Undo.isEmpty() ? .42 : 1.);
            p.setBrush(i == int(m_Resize) ? QColor(68,125,146,230) : QColor(28,47,65,230));
            p.setPen(QPen(Qt::white, i == m_Focus ? 3 : 1));
            p.drawRoundedRect(box.adjusted(2,2,-2,-2),h/3.,h/3.);
            p.drawText(box,Qt::AlignCenter,editorLabel(i));
        }
    }
    return image;
}
