import QtQuick 2.12
import QtQml 2.15

// Each layer holds only the visible part of the page. Freezing the previous
// texture keeps its drawing alive without duplicating interactive controls.
Item {
    id: layers
    property Item page
    property var motion
    property real scrollOffset: 0
    property bool useFirst: true
    x: page.x
    y: page.y + scrollOffset
    width: page.width
    clip: true

    Binding {
        target: layers.page; property: "opacity"; value: layers.motion.alpha
        when: layers.page !== null && layers.GraphicsInfo.api === GraphicsInfo.Software && layers.motion.animation.running
        restoreMode: Binding.RestoreBindingOrValue
    }
    Connections {
        target: layers.motion
        function onSwitchLayer() { layers.useFirst = !layers.useFirst }
    }
    Repeater {
        model: 2
        ShaderEffectSource {
            id: layer
            readonly property bool current: (index === 0) === layers.useFirst
            property Item capturedPage
            property rect capturedRect
            Binding {
                target: layer; property: "capturedPage"; value: layers.page
                when: layer.current
                restoreMode: Binding.RestoreNone
            }
            Binding {
                target: layer; property: "capturedRect"
                value: Qt.rect(0, layers.scrollOffset, layers.width, Math.max(1, layers.height))
                when: layer.current
                restoreMode: Binding.RestoreNone
            }
            sourceItem: capturedPage
            sourceRect: capturedRect
            width: capturedRect.width
            height: capturedRect.height
            // Draw the original page directly after the outgoing page has faded.
            // Software scene graphs may composite a transparent capture onto black.
            visible: motion.animation.running && layers.GraphicsInfo.api !== GraphicsInfo.Software
            hideSource: visible
            live: current
            z: current ? 1 : 0
            x: current ? motion.offset : motion.previousOffset
            opacity: current ? motion.alpha : motion.previousAlpha
        }
    }
}
