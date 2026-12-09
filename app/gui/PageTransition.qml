import QtQuick 2.12
import SystemProperties 1.0

QtObject {
    id: motion
    property int order: 0
    property bool ready: false
    property bool reduced: false
    property real elapsed: 0.65
    property int direction: 1
    property real pageWidth: 0
    // Unit-mass underdamped spring with stiffness 260 and damping ratio 0.62.
    readonly property real decay: 0.62 * Math.sqrt(260)
    readonly property real frequency: Math.sqrt(260 - decay * decay)
    readonly property real position: animation.running ? 1 - Math.exp(-decay * elapsed) *
        (Math.cos(frequency * elapsed) + decay / frequency * Math.sin(frequency * elapsed)) : 1
    readonly property real offset: reduced ? 0 : direction * Math.min(56, pageWidth * 0.18) * (1 - position) *
        (Qt.application.layoutDirection === Qt.RightToLeft ? -1 : 1)
    readonly property real alpha: reduced ? Math.min(1, elapsed / 0.1) : Math.max(0, Math.min(1, position * 1.2))
    signal switchLayer()
    readonly property real previousAlpha: !animation.running ? 0 : reduced ? 1 - alpha : Math.max(0, Math.min(1, 1 - position * 1.5))
    readonly property real previousOffset: reduced ? 0 : -direction * Math.min(56, pageWidth * 0.18) * position / 2 *
        (Qt.application.layoutDirection === Qt.RightToLeft ? -1 : 1)
    property NumberAnimation animation: NumberAnimation {
        target: motion; property: "elapsed"; from: 0; to: motion.reduced ? 0.1 : 0.65; duration: motion.reduced ? 100 : 650
    }
    function enter(nextOrder) {
        direction = nextOrder < order ? -1 : 1
        order = nextOrder
        reduced = SystemProperties.prefersReducedMotion()
        if (ready) {
            switchLayer()
            animation.restart()
        }
    }
    Component.onCompleted: ready = true
}
