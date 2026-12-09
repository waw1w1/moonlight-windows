import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.12

RowLayout {
    id: row
    property string title
    property alias text: field.text
    signal edited()
    signal done()
    spacing: 10
    Label {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        text: row.title
        wrapMode: Text.Wrap
    }
    TextField {
        id: field
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        placeholderText: row.title
        Accessible.name: row.title
        inputMethodHints: Qt.ImhDigitsOnly
        selectByMouse: true
        onTextEdited: {
            var digits = text.replace(/[^0-9]/g, "").slice(0, 5)
            if (digits !== text) {
                var position = text.slice(0, cursorPosition).replace(/[^0-9]/g, "").length
                text = digits
                cursorPosition = Math.min(position, digits.length)
            }
            row.edited()
        }
        function finishEditing() { Qt.inputMethod.hide(); row.done() }
        onAccepted: finishEditing()
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) event.accepted = true
        }
        Keys.onReleased: function(event) {
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                event.accepted = true
                if (!event.isAutoRepeat) finishEditing()
            }
        }
    }
}
