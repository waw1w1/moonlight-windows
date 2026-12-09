import QtQuick 2.12
import QtQuick.Controls 2.5

SettingsEditorReveal {
    id: editor
    property int savedValue
    property bool bitrate: false
    property string defaultLabel
    property int minimum: bitrate ? 500 : 1
    property int maximum: 100
    property alias value: slider.value
    signal accepted(int amount)
    signal restoreDefault()
    width: parent.width
    spacing: 6
    function formatNumber(amount) {
        var rounded = Math.round(amount * 10) / 10
        return rounded.toLocaleString(Qt.locale(), "f", Number.isInteger(rounded) ? 0 : 1)
    }
    function moveFocus(current, delta) {
        var controls = defaultButton.visible ? [slider, saveButton, defaultButton] : [slider, saveButton]
        var index = Math.max(0, Math.min(controls.length - 1, controls.indexOf(current) + delta))
        controls[index].forceActiveFocus(Qt.TabFocusReason)
    }
    function beginEditing() {
        if (!expanded) return
        slider.value = savedValue
        slider.forceActiveFocus(Qt.TabFocusReason)
    }
    onExpandedChanged: beginEditing()
    Component.onCompleted: beginEditing()
    padding: 8
    ClearGlass {
        width: editor.width - 2 * editor.padding
        height: rangeContent.implicitHeight + 32
        radius: 18
        color: "#1affffff"
        border.color: slider.visualFocus ? "#84bbd0" : "#d9ffffff"
        Column {
            id: rangeContent
            x: 16; y: 16; width: parent.width - 32
            Label {
                text: editor.bitrate ? editor.formatNumber(slider.value / 1000) + " Mbps" : editor.formatNumber(slider.value) + "%"
                font.pixelSize: 22; font.bold: true; color: "#192d43"
            }
            Label {
                visible: editor.bitrate
                text: qsTranslate("SettingsView", "About %1 GB per hour at this bitrate").arg(editor.formatNumber(slider.value * .00045))
                color: "#44596e"; font.pixelSize: 14
            }
            Slider {
                id: slider
                width: parent.width; height: 52
                leftPadding: 1; rightPadding: 1
                from: editor.minimum
                to: editor.maximum
                stepSize: editor.bitrate ? 500 : 1
                snapMode: Slider.SnapAlways
                Keys.onUpPressed: editor.moveFocus(slider, -1)
                Keys.onDownPressed: editor.moveFocus(slider, 1)
                Keys.onTabPressed: function(event) { editor.moveFocus(slider, event.modifiers & Qt.ShiftModifier ? -1 : 1) }
                Keys.onBacktabPressed: editor.moveFocus(slider, -1)
                function adjust(delta) {
                    var steps = Math.round((value + delta * keyStep - from) / stepSize)
                    value = Math.max(from, Math.min(to, from + steps * stepSize))
                }
                readonly property int keyStep: editor.bitrate ? 1000 : 1
                Keys.onLeftPressed: adjust(-1)
                Keys.onRightPressed: adjust(1)
                Keys.onReturnPressed: adjust(1)
                Keys.onEnterPressed: adjust(1)
                background: Rectangle {
                    x: 8.5; y: (slider.height - height) / 2
                    width: slider.width - 17; height: 7; radius: 3.5
                    color: "#666e9ab2"
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter; y: 1; width: parent.width - 4
                        height: 2; radius: 1; color: "#70f4fcff"
                    }
                    Rectangle {
                        x: slider.mirrored ? parent.width - width - 1 : 1; y: 1
                        width: 5 + Math.max(0, parent.width - 7) * slider.position
                        height: 5; radius: 2.5; color: "#8b6cc9e1"
                    }
                }
                handle: Canvas {
                    width: 22; height: 24
                    x: 1 + (slider.width - 24) * slider.visualPosition
                    y: (slider.height - height) / 2
                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.beginPath(); ctx.arc(11, 13, 11, 0, 2*Math.PI)
                        ctx.fillStyle = "rgba(35,68,93,0.23)"; ctx.fill()
                        var fill = ctx.createRadialGradient(8, 8.5, 0, 8, 8.5, 13.5)
                        fill.addColorStop(0, "rgba(255,255,255,0.93)")
                        fill.addColorStop(0.5, "rgba(184,235,246,0.62)")
                        fill.addColorStop(1, "rgba(107,182,206,0.64)")
                        ctx.beginPath(); ctx.arc(11, 12, 10, 0, 2*Math.PI)
                        ctx.fillStyle = fill; ctx.fill()
                        ctx.strokeStyle = "rgba(233,249,255,0.79)"; ctx.lineWidth = 0.8; ctx.stroke()
                    }
                }
            }
        }
    }
    ItemDelegate {
        id: saveButton
        Keys.onUpPressed: editor.moveFocus(saveButton, -1)
        Keys.onDownPressed: editor.moveFocus(saveButton, 1)
        Keys.onTabPressed: function(event) { editor.moveFocus(saveButton, event.modifiers & Qt.ShiftModifier ? -1 : 1) }
        Keys.onBacktabPressed: editor.moveFocus(saveButton, -1)
        activeFocusOnTab: true
        width: editor.width - 2 * editor.padding; implicitHeight: 52; leftPadding: 16
        text: qsTranslate("SettingsView", "Save")
        background: ClearGlass { radius: 18; color: "#1affffff"; border.color: parent.visualFocus ? "#84bbd0" : "#d9ffffff" }
        onClicked: editor.accepted(Math.round(slider.value))
    }
    ItemDelegate {
        activeFocusOnTab: true
        id: defaultButton
        Keys.onUpPressed: editor.moveFocus(defaultButton, -1)
        Keys.onDownPressed: editor.moveFocus(defaultButton, 1)
        Keys.onTabPressed: function(event) { editor.moveFocus(defaultButton, event.modifiers & Qt.ShiftModifier ? -1 : 1) }
        Keys.onBacktabPressed: editor.moveFocus(defaultButton, -1)
        visible: !!editor.defaultLabel
        width: editor.width - 2 * editor.padding; implicitHeight: 52; leftPadding: 16
        text: editor.defaultLabel
        background: ClearGlass { radius: 18; color: "#1affffff"; border.color: parent.visualFocus ? "#84bbd0" : "#d9ffffff" }
        onClicked: editor.restoreDefault()
    }
}
