import QtQuick 2.0
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.3
import QtQuick.Window 2.2

ToolButton {
    id: control
    readonly property real corner: height / 2
    function updateLens() {
        var win = control.Window.window
        if (!win || !win.showGlassFocus) return
        if (visible && (hovered || visualFocus)) win.showGlassFocus(control)
        else win.releaseGlassFocus(control)
    }
    onVisibleChanged: updateLens()
    onHoveredChanged: updateLens()
    onVisualFocusChanged: updateLens()
    property string iconSource

    activeFocusOnTab: true
    implicitWidth: text ? Math.max(96, contentItem.implicitWidth + 28) : 48
    icon.color: "#344e64"
    background: GlassSurface { radius: height/2; focused: parent.visualFocus || parent.hovered }
    leftPadding: 12; rightPadding: 12; topPadding: 4; bottomPadding: 4

    icon.source: iconSource
    // Size the icon from the button's height rather than its background.
    // Material's background spans the full button width when the content
    // isn't square, so binding the icon to it feeds the button's width back
    // into its own implicit width and the toolbar layout grows without bound.
    icon.width: 20
    icon.height: 20

    // This determines the size of the Material highlight. We increase it
    // from the default because we use larger than normal icons for TV readability.
    Layout.preferredHeight: 48

    Keys.onReturnPressed: {
        clicked()
    }

    Keys.onEnterPressed: {
        clicked()
    }

    Keys.onRightPressed: {
        nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocus)
    }

    Keys.onLeftPressed: {
        nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocus)
    }
}
