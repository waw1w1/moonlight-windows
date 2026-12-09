import QtQuick 2.12
import SystemProperties 1.0

QtObject {
    id: spring
    property real target: 0
    property real stiffness: 215
    property real dampingRatio: 0.52
    property real destination: 0
    property real displacement: 0
    property real initialVelocity: 0
    property real seconds: 0
    property bool initialized: false
    readonly property real decay: dampingRatio * Math.sqrt(stiffness)
    readonly property real frequency: Math.sqrt(stiffness - decay * decay)
    readonly property real sineWeight: (initialVelocity + decay * displacement) / frequency
    readonly property real wave: displacement * Math.cos(frequency * seconds) + sineWeight * Math.sin(frequency * seconds)
    readonly property real value: animation.running ? destination + Math.exp(-decay * seconds) * wave : destination
    readonly property real velocity: animation.running ? Math.exp(-decay * seconds) *
        (frequency * (sineWeight * Math.cos(frequency * seconds) - displacement * Math.sin(frequency * seconds)) - decay * wave) : 0
    property NumberAnimation animation: NumberAnimation {
        target: spring
        property: "seconds"
        from: 0
        to: 1.2
        duration: 1200
    }
    onTargetChanged: {
        var previous = value
        var speed = velocity
        animation.stop()
        destination = target
        if (initialized && !SystemProperties.prefersReducedMotion()) {
            displacement = previous - destination
            initialVelocity = speed
            animation.restart()
        }
    }
    Component.onCompleted: { destination = target; initialized = true }
}
