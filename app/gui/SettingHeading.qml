import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.3

Button {
    id: row
    property bool available: true
    visible: available
    property string readout: ""
    property string description: ""
    property bool expanded: false
    width: parent.width
    implicitHeight: Math.max(52, body.implicitHeight + 24)
    padding: 12; leftPadding: 16; rightPadding: 16; topInset: 0; bottomInset: 0
    contentItem: RowLayout {
        id: body
        spacing: 8
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Label { Layout.fillWidth: true; text: row.text; color: "#192d43"; font.pixelSize: 17; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
            Label { Layout.fillWidth: true; visible: text.length > 0; text: row.description; color: "#44596e"; font.pixelSize: 14; wrapMode: Text.Wrap }
            Label { Layout.fillWidth: true; visible: text.length > 0; text: row.readout; color: "#225b91"; font.pixelSize: 13; wrapMode: Text.Wrap }
        }
        Label { text: row.expanded ? "⌄" : "›"; color: "#44596e"; font.pixelSize: 18 }
    }
    background: ClearGlass {
        radius: row.expanded ? 23 : 18
        color: row.down ? "#a5daeb" : row.hovered ? "#d4eaf3" : "#1affffff"
        border.color: row.visualFocus ? "#84bbd0" : "#d9ffffff"
    }
}
