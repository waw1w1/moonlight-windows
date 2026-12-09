import QtQuick 2.12
import QtQuick.Controls 2.5

Button {
    id: action
    property bool danger: false
    property bool chevron: false
    property string detail: ""
    property string trailingSymbol: chevron ? "›" : ""
    leftPadding: 14
    rightPadding: trailingSymbol ? 34 : 14
    topPadding: 8
    bottomPadding: 8
    implicitHeight: Math.max(52, contentItem.implicitHeight + topPadding + bottomPadding)
    contentItem: Item {
        implicitHeight: labels.implicitHeight
        Column {
            id: labels
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            spacing: 2
            Text {
                width: parent.width
                text: action.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
                color: action.danger ? "#ffb4ab" : "#f2f8ff"
                wrapMode: Text.Wrap
                verticalAlignment: Text.AlignVCenter
                style: Text.Raised
                styleColor: "#88233440"
            }
            Text {
                width: parent.width
                visible: !!action.detail
                text: action.detail
                font.pixelSize: 13
                color: "#c5dae5"
                wrapMode: Text.Wrap
            }
        }
    }
    background: Rectangle {
        radius: 16
        border.width: action.visualFocus ? 2 : 1
        border.color: action.visualFocus ? "#bfe6fa" : "#60ffffff"
        gradient: Gradient {
            GradientStop { position: 0; color: action.down ? "#45ffffff" : "#23ffffff" }
            GradientStop { position: 1; color: "#0effffff" }
        }
        Text {
            visible: !!action.trailingSymbol
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            text: action.trailingSymbol; font.pixelSize: 20; color: "#dcf2ff"
        }
    }
}
