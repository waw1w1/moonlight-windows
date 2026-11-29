import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Window 2.2
import SystemProperties 1.0

Button {
    id: control
    function updateLens() {
        var win = control.Window.window
        if (!win || !win.showGlassFocus) return
        if (control.visible && (control.hovered || control.visualFocus)) win.showGlassFocus(control)
        else win.releaseGlassFocus(control)
    }
    onHoveredChanged: updateLens()
    onVisualFocusChanged: updateLens()
    onVisibleChanged: updateLens()
    property color tint: "#24ffffff"
    property real corner: 18
    implicitHeight: 52
    hoverEnabled: true
    activeFocusOnTab: true
    scale: down && !SystemProperties.reducedMotion ? .975 : 1
    Behavior on scale { enabled: !SystemProperties.reducedMotion; SpringAnimation { spring: 3.3; damping: .78 } }
    Keys.onReturnPressed: function(event) { if (!event.isAutoRepeat) clicked() }
    Keys.onEnterPressed: function(event) { if (!event.isAutoRepeat) clicked() }
    Keys.onDownPressed: nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason)
    Keys.onUpPressed: nextItemInFocusChain(false).forceActiveFocus(Qt.BacktabFocusReason)
    opacity: enabled ? 1 : .55
    background: GlassSurface {
        radius: control.corner
        tint: control.down ? "#6584d2e6" : control.tint
        focused: control.visualFocus || control.hovered
    }
    contentItem: Text {
        text: control.text
        color: "#192d43"
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font.pixelSize: 15
        font.weight: Font.DemiBold
        elide: Text.ElideRight
    }
}
