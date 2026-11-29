import QtQuick 2.0
import QtQuick.Controls 2.5
import SystemProperties 1.0

Dialog {
    modal: true
    background: GlassSurface { radius: 26; tint: "#eaf3f8fc" }
    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: SystemProperties.reducedMotion ? 0 : 160 }
            NumberAnimation { property: "scale"; from: .95; to: 1; duration: SystemProperties.reducedMotion ? 0 : 260; easing.type: Easing.OutBack }
        }
    }
    anchors.centerIn: Overlay.overlay

    onClosed: {
        // We must force focus back to the last item. If we don't,
        // gamepad and keyboard navigation will break after a
        // dialog appears.
        stackView.forceActiveFocus()
    }
}
