import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.12

FocusScope {
    id: row
    property string title
    property string readout: Math.round(value) + "%"
    property alias value: slider.value
    property alias from: slider.from
    property alias to: slider.to
    property alias stepSize: slider.stepSize
    property int keyStep: stepSize
    signal edited(int amount)

    implicitHeight: Math.max(52, labels.implicitHeight + 12)
    Rectangle {
        anchors.fill: parent
        radius: 18
        color: "#1cffffff"
        border.color: slider.visualFocus ? "#bfe6fa" : "#45ffffff"
    }
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 12
        ColumnLayout {
            id: labels
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 2
            Label { text: row.title; Layout.fillWidth: true; wrapMode: Text.Wrap; font.bold: true }
            Label { text: row.readout; font.pixelSize: 13 }
        }
        Slider {
            id: slider
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.preferredHeight: 48
            focus: true
            from: 0
            to: 100
            stepSize: 1
            snapMode: Slider.SnapAlways
            Accessible.name: row.title
            onMoved: row.edited(Math.round(value))
            function adjust(delta) {
                var next = from + Math.round((value + delta * row.keyStep - from) / stepSize) * stepSize
                next = Math.max(from, Math.min(to, next))
                if (next === value) return
                value = next
                row.edited(next)
            }
            Keys.onLeftPressed: adjust(-1)
            Keys.onRightPressed: adjust(1)
            Keys.onReturnPressed: adjust(1)
            Keys.onEnterPressed: adjust(1)
            Keys.onSpacePressed: adjust(1)
        }
    }
}
