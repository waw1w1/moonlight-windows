import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.12

ColumnLayout {
    id: choice
    property string title
    property var model: []
    property int currentIndex: 0
    property bool opened: false
    readonly property alias trigger: trigger
    signal selected(int index)
    function choose(index) {
        currentIndex = index
        selected(index)
    }
    spacing: 3
    onVisibleChanged: if (!visible) opened = false

    IslandAction {
        id: trigger
        Layout.fillWidth: true
        text: choice.title
        detail: choice.model[choice.currentIndex] || ""
        trailingSymbol: choice.opened ? "⌄" : "›"
        Accessible.checkable: true
        Accessible.checked: choice.opened
        onClicked: choice.opened = !choice.opened
        function adjust(delta) {
            choice.choose(Math.max(0, Math.min(choice.model.length - 1, choice.currentIndex + delta)))
        }
    }
    SpringPosition { id: reveal; target: choice.opened ? 1 : 0; stiffness: 260; dampingRatio: 0.62 }
    Repeater {
        model: choice.opened ? choice.model : []
        IslandAction {
            opacity: Math.max(0, Math.min(1, reveal.value))
            transform: Translate { y: (reveal.value - 1) * 8 }
            Layout.leftMargin: 10
            Layout.fillWidth: true
            text: modelData
            trailingSymbol: index === choice.currentIndex ? "✓" : ""
            Accessible.selected: index === choice.currentIndex
            onClicked: {
                trigger.forceActiveFocus(Qt.TabFocusReason)
                choice.choose(index)
                choice.opened = false
            }
        }
    }
}
