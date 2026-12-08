import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Window 2.2
import SystemProperties 1.0

Item {
    id: row
    property string title
    property string sectionTitle: ""
    property string detail: ""
    property string timing: ""
    property string summary
    property Item choices: null
    property Item owner
    readonly property string searchDetails: {
        if (!owner || !owner.query) return ""
        var terms = [summary, detail, timing, sectionTitle]
        function collect(item) {
            if (typeof item.textAt === "function" && typeof item.count === "number") {
                for (var n = 0; n < item.count; ++n) terms.push(item.textAt(n))
                return
            }
            if (typeof item.text === "string") { terms.push(item.text); return }
            for (var i = 0; i < item.children.length; ++i) collect(item.children[i])
        }
        collect(editor)
        return terms.join(" ")
    }
    readonly property bool expanded: owner && owner.openEditor === row
    function focusRow() { face.forceActiveFocus() }
    function selectOption(index) {
        choices.currentIndex = index
        choices.activated(index)
        owner.openEditor = null
        face.forceActiveFocus()
    }
    default property alias controls: editor.data
    implicitHeight: face.height + reveal.height
    GlassSurface { anchors.fill: parent; radius: row.expanded ? 23 : 18; focused: face.visualFocus || face.hovered }
    Button {
        id: face
        width: parent.width; height: Math.max(52, caption.implicitHeight + 24); leftPadding: 16; rightPadding: 16; topPadding: 12; bottomPadding: 12
        activeFocusOnTab: true; hoverEnabled: true; background: Item {}
        Accessible.name: row.title + " " + row.summary
        onClicked: if (row.owner) row.owner.openEditor = row.expanded ? null : row
        Accessible.description: row.detail + " " + row.timing
        contentItem: Item {
            SettingCaption {
                id: caption
                width: parent.width - 36
                anchors.verticalCenter: parent.verticalCenter
                title: row.title; detail: row.detail
                meta: [row.summary, row.timing].filter(Boolean).join("  ·  ")
            }
            Text {
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                text: row.expanded ? "⌃" : "›"; font.pixelSize: 19; color: "#44596e"
            }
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
            Repeater {
                model: row.expanded && row.choices ? row.choices.count : 0
                delegate: GlassButton {
                    width: editor.width
                    height: 48
                    text: row.choices ? row.choices.textAt(index) : ""
                    tint: row.choices && row.choices.currentIndex === index ? "#5584d2e6" : "#24ffffff"
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: row.choices && row.choices.currentIndex === index
                    enabled: row.choices && row.choices.enabled
                    onClicked: row.selectOption(index)
                }
            }
        }
    }
}
