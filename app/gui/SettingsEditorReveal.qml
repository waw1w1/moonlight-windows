import QtQuick 2.12
import SystemProperties 1.0

Item {
    id: panel
    property var heading
    readonly property bool expanded: !!heading && heading.expanded
    property alias spacing: content.spacing
    property alias padding: content.padding
    default property alias editorContent: content.data
    property real progress: expanded ? 1 : 0
    property real fade: expanded ? 1 : 0
    width: parent.width
    implicitHeight: content.implicitHeight * progress
    visible: expanded || progress > 0
    enabled: expanded
    clip: true

    Behavior on progress {
        enabled: !SystemProperties.prefersReducedMotion()
        NumberAnimation {
            duration: panel.expanded ? 410 : 390
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.26, 0.08, 0.24, 1, 1, 1]
        }
    }
    Behavior on fade {
        enabled: !SystemProperties.prefersReducedMotion()
        SequentialAnimation {
            PauseAnimation { duration: panel.expanded ? 110 : 0 }
            NumberAnimation {
                duration: panel.expanded ? 230 : 170
                easing.type: Easing.BezierSpline
                easing.bezierCurve: [0.26, 0.08, 0.24, 1, 1, 1]
            }
        }
    }
    property Column contents: Column {
        id: content
        parent: panel
        width: panel.width
        opacity: panel.fade
    }
}
