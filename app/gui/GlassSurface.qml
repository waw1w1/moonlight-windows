import QtQuick 2.9

Rectangle {
    property color tint: "#35ffffff"
    property bool focused: false
    radius: 18
    color: tint
    // A native outline stays local to the control during scrolling and resizing.
    border.width: focused ? 2 : 1
    border.color: focused ? "#498ca5" : "#aaffffff"
}
