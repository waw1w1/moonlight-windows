import QtQuick 2.9

Rectangle {
    id: glass
    property color tint: "#24ffffff"
    property bool focused: false
    radius: 18
    color: tint
    Rectangle {
        z: -1
        anchors.fill: parent
        anchors.topMargin: 3
        anchors.bottomMargin: -3
        radius: glass.radius
        color: "#08283f55"
    }
    Rectangle {
        anchors.fill: parent
        radius: glass.radius
        gradient: Gradient {
            GradientStop { position: 0; color: "#29ffffff" }
            GradientStop { position: .28; color: "transparent" }
            GradientStop { position: .76; color: "transparent" }
            GradientStop { position: 1; color: "#1463aed2" }
        }
        border.color: glass.focused ? "#ffffff" : "#bfffffff"
        border.width: glass.focused ? 2 : 1
    }
}
