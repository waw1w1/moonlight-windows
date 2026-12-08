import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Window 2.2
import SystemProperties 1.0

Switch {
    id: control
    property string sectionTitle: ""
    property string detail: ""
    property string timing: ""
    Accessible.description: [detail, timing].filter(Boolean).join(". ")
    leftPadding: 16; rightPadding: 80; topPadding: 12; bottomPadding: 12
    function updateLens() {
        var win = control.Window.window
        if (!win || !win.showGlassFocus) return
        if (control.visible && (control.hovered || control.visualFocus)) win.showGlassFocus(control)
        else win.releaseGlassFocus(control)
    }
    onHoveredChanged: updateLens()
    onVisualFocusChanged: updateLens()
    onVisibleChanged: updateLens()
    implicitHeight: Math.max(52, caption.implicitHeight + topPadding + bottomPadding)
    hoverEnabled: true
    background: GlassSurface { focused: control.hovered || control.visualFocus }
    contentItem: SettingCaption {
        id: caption
        title: control.text; detail: control.detail; meta: control.timing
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
