import QtQuick 2.12
import QtQuick.Window 2.12
import QtQuick.Controls 2.5

Item {
    id: lens
    property Item surface
    property Item target: null
    property bool initialized: false
    anchors.fill: parent
    z: 20
    function isTarget(item) {
        return (item instanceof Control || item instanceof TextInput) &&
                item.visible && item.enabled && item.activeFocusOnTab
    }
    function place(item) {
        if (!isTarget(item)) { target = null; return }
        var pos = item.mapToItem(lens,0,0)
        target = item
        ring.x = pos.x - 4; ring.y = pos.y - 4
        ring.width = item.width + 8; ring.height = item.height + 8
        initialized = true
    }
    function keyboardFocus() {
        var item = Window.activeFocusItem
        place(item && item.visualFocus ? item : null)
    }
    Window.onActiveFocusItemChanged: keyboardFocus()
    HoverHandler {
        onPointChanged: {
            if (!hovered || !surface) { keyboardFocus(); return }
            var item = surface
            var p = lens.mapToItem(item,point.position.x,point.position.y)
            var found = null
            while (item) {
                if (isTarget(item)) found = item
                var child = item.childAt(p.x,p.y)
                if (!child) break
                p = item.mapToItem(child,p.x,p.y)
                item = child
            }
            place(found)
        }
        onHoveredChanged: if (!hovered) keyboardFocus()
    }
    Rectangle {
        id: ring
        visible: !!target && target.visible
        color: "#1affffff"; border.width: 2; border.color: "#ebffffff"
        radius: Math.min(height/2, 21)
        Behavior on x { enabled: initialized; SpringAnimation { spring: 4.2; damping: .83 } }
        Behavior on y { enabled: initialized; SpringAnimation { spring: 4.2; damping: .83 } }
        Behavior on width { enabled: initialized; SpringAnimation { spring: 4.2; damping: .88 } }
        Behavior on height { enabled: initialized; SpringAnimation { spring: 4.2; damping: .88 } }
    }
}
