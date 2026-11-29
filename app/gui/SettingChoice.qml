import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Window 2.2
import SystemProperties 1.0

Item {
    id: row
    property string title
    property string summary
    property Item owner
    readonly property bool expanded: owner && owner.openEditor === row
    default property alias controls: editor.data
    implicitHeight: face.height + reveal.height
    GlassSurface { anchors.fill: parent; radius: row.expanded ? 23 : 18; focused: face.visualFocus || face.hovered }
    Button {
        id: face
        width: parent.width; height: 52; leftPadding: 14; rightPadding: 14
        activeFocusOnTab: true; hoverEnabled: true; background: Item {}
        Accessible.name: row.title + " " + row.summary
        onClicked: if (row.owner) row.owner.openEditor = row.expanded ? null : row
        contentItem: Row {
            spacing: 10
            Text { width: Math.max(0,parent.width - value.width - 10); height: parent.height; text: row.title; color: "#192d43"; font.pixelSize: 15; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
            Text { id: value; width: Math.min(implicitWidth,parent.width*.47); height: parent.height; text: row.summary + (row.expanded ? "   ⌃" : "   ›"); color: "#44596e"; font.pixelSize: 14; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
        }
    }
    Item {
        id: reveal
        y: face.height; width: parent.width; clip: true
        height: row.expanded ? editor.implicitHeight + 14 : 0
        Behavior on height { enabled: !SystemProperties.reducedMotion; NumberAnimation { duration: 260; easing.type: Easing.BezierSpline; easing.bezierCurve: [.26,.08,.24,1,1,1] } }
        Column {
            id: editor
            x: 14; width: parent.width - 28; spacing: 6
            enabled: row.expanded
            visible: reveal.height > 0
            opacity: row.expanded ? 1 : 0
            Behavior on opacity { enabled: !SystemProperties.reducedMotion; NumberAnimation { duration: 140 } }
        }
    }
}
