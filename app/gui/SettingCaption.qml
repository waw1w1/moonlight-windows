import QtQuick 2.9

Column {
    property string title
    property string detail
    property string meta
    spacing: 4
    Text {
        width: parent.width
        text: parent.title
        font.pixelSize: 17; font.weight: Font.DemiBold
        color: parent.enabled ? "#192d43" : "#44596e"
        wrapMode: Text.Wrap
    }
    Text {
        width: parent.width; visible: text.length > 0
        text: parent.detail; font.pixelSize: 14; color: "#44596e"; wrapMode: Text.Wrap
    }
    Text {
        width: parent.width; visible: text.length > 0
        text: parent.meta; font.pixelSize: 13; color: "#225b91"; wrapMode: Text.Wrap
    }
}
