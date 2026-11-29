import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Window 2.2
import SystemProperties 1.0

Switch {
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
    implicitHeight: Math.max(52, caption.implicitHeight + 20)
    hoverEnabled: true
    background: GlassSurface { focused: control.hovered || control.visualFocus }
    contentItem: Text {
        id: caption
        leftPadding: 14; rightPadding: 80
        text: control.text; color: "#192d43"; font.pixelSize: 15
        verticalAlignment: Text.AlignVCenter; wrapMode: Text.Wrap
    }
    indicator: GlassSurface {
        x: control.width - width - 14; anchors.verticalCenter: parent.verticalCenter
        width: 52; height: 30; radius: 15
        tint: control.checked ? "#8384d2e6" : "#306a8194"
        Rectangle {
            x: control.checked ? 25 : 3; y: 3; width: 24; height: 24; radius: 12
            color: "#fbfdff"; border.color: "#b3c9d6"
            Behavior on x { enabled: !SystemProperties.reducedMotion; NumberAnimation { duration: 190; easing.type: Easing.OutBack } }
        }
    }
}
