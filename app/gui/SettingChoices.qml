import QtQuick 2.12
import QtQuick.Controls 2.5

SettingsEditorReveal {
    id: list
    property var control
    property var confirmSelection
    signal selected()
    function commit(index) {
        control.currentIndex = index
        control.activated(index)
        selected()
    }
    function focusFirst() {
        var first = choices.itemAt(0)
        if (first) first.forceActiveFocus(Qt.TabFocusReason)
    }
    width: parent.width
    padding: 8
    spacing: 6
    onExpandedChanged: if (expanded) Qt.callLater(function() {
        if (!expanded || !control) return
        focusFirst()
    })
    Repeater {
        id: choices
        model: list.visible && list.control ? list.control.count : 0
        ItemDelegate {
            id: option
            activeFocusOnTab: true
            function moveFocus(delta) {
                var next = Math.max(0, Math.min(choices.count - 1, index + delta))
                choices.itemAt(next).forceActiveFocus(Qt.TabFocusReason)
            }
            Keys.onDownPressed: moveFocus(1)
            Keys.onUpPressed: moveFocus(-1)
            Keys.onTabPressed: function(event) { moveFocus(event.modifiers & Qt.ShiftModifier ? -1 : 1) }
            Keys.onBacktabPressed: moveFocus(-1)
            Keys.onReturnPressed: function(event) { if (!event.isAutoRepeat) option.clicked() }
            Keys.onEnterPressed: function(event) { if (!event.isAutoRepeat) option.clicked() }
            width: list.width - 2 * list.padding
            implicitHeight: 52
            text: list.control.textAt(index)
            Accessible.role: Accessible.RadioButton
            Accessible.checked: list.control.currentIndex === index
            leftPadding: 16
            rightPadding: 36
            background: ClearGlass { radius: 18; color: parent.down ? "#3384d2e6" : "#1affffff" }
            Label { anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
                text: "✓"; color: "#225b91"; visible: list.control.currentIndex === index }
            onClicked: {
                if (!list.confirmSelection || !list.confirmSelection(list, index)) list.commit(index)
            }
        }
    }
}
