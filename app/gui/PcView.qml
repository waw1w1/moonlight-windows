import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.3
import QtQuick.Window 2.12

import ComputerModel 1.0

import ComputerManager 1.0
import StreamingPreferences 1.0
import SystemProperties 1.0
import SdlGamepadKeyNavigation 1.0

Item {
    property ComputerModel computerModel : createModel()

    id: pcGrid
    focus: true
    activeFocusOnTab: true
    objectName: "Moonbeam"

    StackView.onActivated: {
        // Setup signals on CM
        ComputerManager.computerAddCompleted.connect(addComplete)

        SdlGamepadKeyNavigation.setUiNavMode(true)
        hostFace.forceActiveFocus()
    }

    StackView.onDeactivating: {
        SdlGamepadKeyNavigation.setUiNavMode(false)
        ComputerManager.computerAddCompleted.disconnect(addComplete)
    }

    function pairingComplete(error)
    {
        pin = ""
        hostFace.forceActiveFocus()

        // Display a failed dialog if we got an error
        if (error !== undefined) {
            errorDialog.text = error
            errorDialog.helpText = ""
            errorDialog.open()
        }
    }

    function addComplete(success, detectedPortBlocking)
    {
        adding = false
        if (success) {
            closeAdd()
            expanded = false
        } else if (showAdd) {
            addMessage = detectedPortBlocking ? qsTr("The network connection is blocking Moonbeam.") : qsTr("Unable to connect to the specified PC.")
        }
    }

    function createModel()
    {
        var model = Qt.createQmlObject('import ComputerModel 1.0; ComputerModel {}', parent, '')
        model.initialize(ComputerManager)
        model.pairingCompleted.connect(pairingComplete)
        model.connectionTestCompleted.connect(testConnectionDialog.connectionTestComplete)
        return model
    }

    Keys.onPressed: function(event) {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) {
            event.accepted = backFromHostPage()
        } else if (!pin && !showAdd && (event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown)) {
            if (hosts.count > 1) selectHost((selectedIndex + hosts.count + (event.key === Qt.Key_PageDown ? 1 : -1)) % hosts.count, true)
            event.accepted = true
        }
    }
    function backFromHostPage() {
        if (pin) computerModel.cancelPairing()
        else if (showAdd) closeAdd()
        else if (hostPage) {
            hostPage = ""
            if (returnRow) returnRow.forceActiveFocus()
        } else if (showMore) {
            showMore = false
            moreButton.forceActiveFocus()
        } else if (expanded) {
            expanded = false
            hostFace.forceActiveFocus()
        } else return false
        return true
    }
    property int selectedIndex: 0
    property string pin: ""
    property bool addFromHostList: false
    property bool showAdd: false
    property string addMessage: ""
    property bool adding: false
    property string hostPage: ""
    property Item returnRow: null
    property bool showMore: false
    property bool expanded: false
    onExpandedChanged: if (!expanded) showMore = false
    function openAdd() {
        if (pin || showAdd) return
        addMessage = ""
        addFromHostList = expanded
        expanded = false
        showAdd = true
        address.forceActiveFocus()
    }
    function closeAdd() {
        if (!showAdd) return
        expanded = addFromHostList
        showAdd = false
        address.clear()
        if (expanded) addHostButton.forceActiveFocus()
        else hostFace.forceActiveFocus()
    }
    function submitAddress() {
        if (adding) return
        if (!address.text.trim()) { addMessage = qsTr("Enter a host address."); return }
        adding = true
        addMessage = qsTr("Checking address…")
        ComputerManager.addNewHostManually(address.text.trim())
    }
    property string busyNoticeHost: ""
    property var host: null
    property string armedAction: ""
    property string actionFeedback: ""
    function confirmHostAction(action) {
        if (!host) return
        var key = host.uuid + "/" + action + (action === "quit" ? host.gameId : "")
        if (armedAction !== key) {
            armedAction = key
            confirmationTimer.restart()
        } else {
            armedAction = ""
            if (action === "delete") {
                var row = selectedIndex
                expanded = false
                computerModel.deleteComputer(row)
            } else ComputerManager.confirmHostAction(host.uuid, action === "unpair", host.gameId)
        }
    }
    Timer { id: confirmationTimer; interval: 4000; onTriggered: armedAction = "" }
    Connections {
        target: ComputerManager
        function onHostActionCompleted(uuid, error) {
            if (host && host.uuid === uuid) actionFeedback = error || qsTr("Done")
        }
    }
    onShowMoreChanged: if (!showMore) { hostPage = ""; armedAction = ""; actionFeedback = "" }
    onHostChanged: { busyNoticeHost = ""; armedAction = ""; actionFeedback = "" }

    function selectHost(index, remember) {
        selectedIndex = Math.max(0, Math.min(index, hosts.count - 1))
        host = hosts.itemAt(selectedIndex)
        if (host && remember) computerModel.rememberHost(host.uuid)
    }
    function reconcileHosts() {
        var preferred = computerModel.rememberedHost()
        var firstOnline = -1, firstBusy = -1
        for (var i = 0; i < hosts.count; ++i) {
            var item = hosts.itemAt(i)
            if (!item) continue
            if (item.uuid === preferred) { selectHost(i); return }
            if (item.online && item.paired) {
                if (firstOnline < 0) firstOnline = i
                if (firstBusy < 0 && item.busy) firstBusy = i
            }
        }
        selectHost(firstBusy >= 0 ? firstBusy : firstOnline >= 0 ? firstOnline : 0, true)
    }
    function showApps() {
        stackView.push("qrc:/gui/AppView.qml", {computerIndex: selectedIndex, objectName: host.name, showGames: true})
    }
    function connectDesktop() {
        if (!host) { openAdd(); return }
        if (!host.online) { computerModel.wakeComputer(selectedIndex); return }
        if (!host.paired) {
            pin = computerModel.generatePinString()
            computerModel.pairComputer(selectedIndex, pin)
            return
        }
        if (host.appsFailed) { computerModel.retryApps(selectedIndex); return }
        var session = computerModel.desktopSession(selectedIndex)
        if (session) stackView.push("qrc:/gui/StreamSegue.qml", {appName: qsTr("Desktop"), desktopCover: true, session: session, isResume: host.busy})
        else if (host.busy) busyNoticeHost = host.uuid
    }

    Flickable {
        anchors.fill: parent
        contentHeight: Math.max(height, card.y + card.height + 20)
        clip: true
        ClearGlass {
            id: card
            x: (parent.width - width) / 2
            y: Math.max(0, 64 - toolBar.height + Math.max(14, Math.min(122, (pcGrid.height + toolBar.height - 32) * (pcGrid.height > pcGrid.width ? 0.13 : 0.18))))
            width: Math.min(470, pcGrid.width - 40)
            property int inset: pcGrid.height > pcGrid.width ? 16 : 22
            height: cardBody.implicitHeight + inset * 2
            Behavior on height { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
            radius: 31
            color: "#1fffffff"
            ColumnLayout {
                id: cardBody
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: card.inset }
                spacing: 12
                Button {
                    id: hostFace
                    Layout.fillWidth: true
                    topInset: 0; bottomInset: 0
                    Layout.preferredHeight: 68
                    enabled: !pin && !adding
                    property bool menuGesture: false
                    function openActions() { if (host && !pin && !adding) { expanded = true; showMore = true } }
                    Keys.onMenuPressed: openActions()
                    onPressed: menuGesture = false
                    onPressAndHold: { if (host) { menuGesture = true; openActions() } }
                    TapHandler { acceptedButtons: Qt.RightButton; onTapped: hostFace.openActions() }
                    onClicked: if (!menuGesture) showAdd ? closeAdd() : host ? expanded = !expanded : openAdd()
                    background: ClearGlass {
                        radius: expanded ? 23 : 19
                        color: hostFace.down ? "#3384d2e6" : "#11ffffff"
                        border.color: hostFace.activeFocus ? "#70aac3" : "white"
                    }
                    contentItem: RowLayout {
                        spacing: 12
                        ClearGlass {
                            Layout.preferredWidth: 42
                            Layout.preferredHeight: 42
                            radius: 13
                            color: "#25a5d7e7"
                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 11; width: 23; height: 16; radius: 2; color: "transparent"; border.color: "#225b91"; border.width: 2
                                Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: 16; width: 2; height: 3; color: "#225b91" }
                                Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: 19; width: 10; height: 2; color: "#225b91" }
                            }
                        }
                        ColumnLayout {
                            spacing: 3
                            Layout.fillWidth: true
                            Label {
                                Layout.fillWidth: true
                                text: host ? host.name : qsTr("Looking for hosts")
                                font.pixelSize: 17
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            RowLayout {
                                visible: host !== null
                                spacing: 6
                                Rectangle { width: 8; height: 8; radius: 4; color: host && host.online ? (host.paired ? "#13704d" : "#975008") : "#8191a2" }
                                Label { text: host ? host.status : ""; font.pixelSize: 14; color: "#44596e" }
                            }
                        }
                        Label { text: expanded ? "⌃" : "⌄" }
                    }
                }
                Flickable {
                    id: hostPanel
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(panelBody.implicitHeight, Math.max(92, (pcGrid.height + toolBar.height - 32) * 0.53))
                    visible: expanded || showAdd
                    clip: true
                    contentWidth: width
                    contentHeight: panelBody.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    readonly property string section: showAdd ? "add" : hostPage || (showMore ? "actions" : "list")
                    readonly property int depth: hostPage ? 3 : showMore || (showAdd && addFromHostList) ? 2 : 1
                    onSectionChanged: Qt.callLater(changeSection)
                    function changeSection() {
                        contentY = 0
                        panelMotion.enter(depth)
                        revealFocus()
                    }
                    function revealFocus() {
                        var item = pcGrid.Window.activeFocusItem
                        if (!visible || !item) return
                        for (var node = item; node; node = node.parent) {
                            if (node !== panelBody) continue
                            var top = item.mapToItem(panelBody, 0, 0).y
                            if (top < contentY) contentY = top
                            else if (top + item.height > contentY + height)
                                contentY = Math.max(0, Math.min(contentHeight - height, top + item.height - height))
                            break
                        }
                    }
                    Connections {
                        target: pcGrid.Window.window
                        function onActiveFocusItemChanged() { hostPanel.revealFocus() }
                    }
                    PageTransition { id: panelMotion; pageWidth: hostPanel.width }
                    PageLayers {
                        page: panelBody
                        motion: panelMotion
                        scrollOffset: hostPanel.contentY
                        height: hostPanel.height
                        z: 1
                    }
                    ColumnLayout {
                        id: panelBody
                        width: hostPanel.width
                        ColumnLayout {
                            visible: expanded && !hostPage
                            Layout.fillWidth: true
                            Repeater {
                                id: hosts
                                model: computerModel
                                onItemAdded: Qt.callLater(reconcileHosts)
                                onItemRemoved: Qt.callLater(reconcileHosts)
                                delegate: ItemDelegate {
                                    property string name: model.name
                                    property bool online: model.online
                                    property bool paired: model.paired
                                    property bool appsLoaded: model.appListLoaded
                                    property string runningName: model.runningName
                                    property bool appsFailed: model.appListFailed
                                    property int gameId: model.currentGameId
                                    property bool busy: model.busy
                                    onBusyChanged: if (!busy && pcGrid.busyNoticeHost === uuid) pcGrid.busyNoticeHost = ""
                                    property int wakeStatus: model.wakeStatus
                                    property bool waking: wakeStatus === ComputerModel.Sending || wakeStatus === ComputerModel.Waiting
                                    property bool wakeable: model.wakeable
                                    property bool unknown: model.statusUnknown
                                    property bool supported: model.serverSupported
                                    property bool hasDesktop: model.hasDesktop
                                    property string uuid: model.uuid
                                    property bool nvidiaServer: model.nvidiaServer
                                    property bool superScreen: model.supportsSuperScreen
                                    property string status: unknown ? qsTr("Connecting") : !online ? qsTr("Offline") : !paired ? qsTr("Not paired") :
                                        !busy ? qsTr("Online") : runningName ? qsTr("Online · Running %1").arg(runningName) : qsTr("Online · An app is running")
                                    Layout.fillWidth: true
                                    visible: !showMore
                                    Layout.preferredHeight: 64
                                    text: name + "   ·   " + status
                                    highlighted: index === selectedIndex
                                    onClicked: { selectHost(index, true); expanded = false }
                                }
                            }
                            Button { id: addHostButton; visible: !showMore; Layout.fillWidth: true; text: qsTr("Add host"); onClicked: openAdd() }
                            Button {
                                visible: host !== null && !showMore
                                Layout.fillWidth: true
                                id: moreButton
                                text: qsTr("More")
                                onClicked: showMore = !showMore
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                id: moreActions
                                visible: showMore && !hostPage
                                Button { text: qsTr("Back"); onClicked: backFromHostPage() }
                                ItemDelegate { Layout.fillWidth: true; visible: !!host && host.online && host.paired && host.busy
                                    text: host && armedAction === host.uuid + "/quit" + host.gameId ? qsTr("Press again to quit") : qsTr("Quit running app")
                                    onClicked: confirmHostAction("quit")
                                }
                                ItemDelegate { Layout.fillWidth: true; visible: !!host && host.online && !host.paired
                                    text: qsTr("Pair"); onClicked: { expanded = false; connectDesktop() }
                                }
                                ItemDelegate { Layout.fillWidth: true; visible: !!host && !host.online && host.wakeable
                                    text: qsTr("Wake PC"); enabled: !!host && !host.waking; onClicked: computerModel.wakeComputer(selectedIndex)
                                }
                                Label { Layout.fillWidth: true; visible: !!actionFeedback; text: actionFeedback; wrapMode: Text.Wrap }
                                ItemDelegate { Layout.fillWidth: true; text: qsTr("Super Screen"); visible: !!host && host.online && host.superScreen && host.paired; height: visible ? implicitHeight : 0; onClicked: { returnRow = this; screenDialog.edit(host.uuid) } }
                                ItemDelegate {
                                    Layout.fillWidth: true; visible: !!host && host.nvidiaServer
                                    text: qsTr("NVIDIA GameStream End-of-Service")
                                    onClicked: Qt.openUrlExternally("https://github.com/moonlight-stream/moonlight-docs/wiki/NVIDIA-GameStream-End-Of-Service-Announcement-FAQ")
                                }
                                ItemDelegate { Layout.fillWidth: true; text: qsTr("Test Network"); onClicked: { returnRow = this; testConnectionDialog.open(); computerModel.testConnectionForComputer(selectedIndex) } }
                                ItemDelegate { Layout.fillWidth: true; text: qsTr("View Details"); onClicked: { returnRow = this; hostPage = "details" } }
                                ItemDelegate { Layout.fillWidth: true; visible: !!host && host.online && host.paired
                                    text: host && armedAction === host.uuid + "/unpair" ? qsTr("Press again to unpair") : qsTr("Unpair")
                                    onClicked: confirmHostAction("unpair")
                                }
                                ItemDelegate { Layout.fillWidth: true; text: host && armedAction === host.uuid + "/delete" ? qsTr("Press again to remove") : qsTr("Delete PC"); onClicked: confirmHostAction("delete") }
                            }
                        }
                        ColumnLayout {
                            visible: expanded && !!hostPage
                            Layout.fillWidth: true
                            Button { text: qsTr("Back"); onClicked: backFromHostPage() }
                            Label {
                                Layout.fillWidth: true; wrapMode: Text.Wrap
                                visible: hostPage === "details" || hostPage === "network"
                                text: hostPage === "network" ? testConnectionDialog.text : host ? computerModel.detailsFor(selectedIndex) : ""
                            }
                            ColumnLayout {
                                id: screenDialog
                                Layout.fillWidth: true
                                visible: hostPage === "screen"
                                property string uuid
                                function edit(id) {
                                    uuid = id
                                    var conf = computerModel.superScreen(id)
                                    screenEnabled.checked = conf.enabled
                                    screenMode.currentIndex = ["host","client","custom"].indexOf(conf.mode)
                                    screenWidth.value = conf.width; screenHeight.value = conf.height; screenHz.value = conf.hz
                                    expanded = true; showMore = true; hostPage = "screen"
                                }
                                function accept() {
                                    computerModel.saveSuperScreen(uuid, screenEnabled.checked, ["host","client","custom"][screenMode.currentIndex], screenWidth.value, screenHeight.value, screenHz.value)
                                    backFromHostPage()
                                }
                                Switch { id: screenEnabled; text: qsTr("Enable Super Screen") }
                                ComboBox { id: screenMode; model: [qsTr("Match host"), qsTr("Match client"), qsTr("Custom")]; enabled: screenEnabled.checked }
                                GridLayout {
                                    columns: 2
                                    enabled: screenEnabled.checked
                                    Label { text: qsTr("Width"); visible: screenWidth.visible }
                                    SpinBox { id: screenWidth; visible: screenMode.currentIndex === 2; editable: true; from: 1; to: 16384 }
                                    Label { text: qsTr("Height"); visible: screenHeight.visible }
                                    SpinBox { id: screenHeight; visible: screenMode.currentIndex === 2; editable: true; from: 1; to: 16384 }
                                    Label { text: qsTr("Refresh rate (Hz)") }
                                    SpinBox { id: screenHz; editable: true; from: 1; to: 1000 }
                                }
                                Button { text: qsTr("Save"); onClicked: screenDialog.accept() }
                            }
                        }
                        ColumnLayout {
                            visible: showAdd
                            Layout.fillWidth: true
                            Button { visible: addFromHostList; text: qsTr("Back"); onClicked: closeAdd() }
                            Label { text: qsTr("Add host"); font.pixelSize: 17; font.weight: Font.DemiBold }
                            Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("IP address or host name, optionally with a port"); color: "#44596e" }
                            TextField {
                                id: address
                                Layout.fillWidth: true; Layout.preferredHeight: 52; leftPadding: 16
                                placeholderText: qsTr("e.g. 192.168.1.20")
                                background: ClearGlass { radius: 16; color: "#1691aabb" }
                                enabled: !adding
                                onTextEdited: {
                                    var normalized = text.replace(/[。．]/g, ".").replace(/：/g, ":")
                                    if (normalized !== text) text = normalized
                                    addMessage = ""
                                }
                                onAccepted: submitAddress()
                            }
                            Label { Layout.fillWidth: true; wrapMode: Text.Wrap; visible: !!addMessage; text: addMessage }
                            Button {
                                Layout.fillWidth: true; Layout.preferredHeight: 52; topInset: 0; bottomInset: 0
                                text: qsTr("Add"); enabled: !adding; onClicked: submitAddress()
                                background: ClearGlass { radius: 26; color: "#e66fb0ff" }
                            }
                        }
                    }
                }
                ColumnLayout {
                    visible: !!pin
                    Layout.fillWidth: true
                    Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Enter this PIN on your host PC.") }
                    Label { text: pin; font.pixelSize: 32; font.bold: true }
                    Button { text: qsTr("Cancel"); onClicked: computerModel.cancelPairing() }
                }
                Button {
                    id: primaryAction
                    Layout.fillWidth: true
                    topInset: 0; bottomInset: 0
                    font.pixelSize: 16
                    Layout.preferredHeight: 54
                    visible: !expanded && !showAdd && !pin
                    enabled: !host || (!host.unknown && (host.online ? host.supported && (!host.paired || host.hasDesktop || host.appsFailed) : host.wakeable && !host.waking))
                    text: !host ? qsTr("Add host") : host.unknown ? qsTr("Checking") :
                          host.wakeStatus === ComputerModel.Sending ? qsTr("Sending wake request…") :
                          host.wakeStatus === ComputerModel.Waiting ? qsTr("Waiting for host…") :
                          !host.online ? (host.wakeable ? qsTr("Wake PC") : qsTr("Offline")) :
                          !host.paired ? qsTr("Pair") : host.appsFailed ? qsTr("Retry") : qsTr("Connect to desktop")
                    font.bold: true
                    background: ClearGlass { radius: 18; color: primaryAction.down ? "#99d1e5" : "#5584d2e6"; border.color: primaryAction.activeFocus ? "#70aac3" : "white" }
                    onClicked: connectDesktop()
                }
                Label {
                    Layout.fillWidth: true
                    visible: !expanded && !showAdd && host && !host.online &&
                             (host.wakeStatus === ComputerModel.TimedOut || host.wakeStatus === ComputerModel.SendFailed)
                    text: host && host.wakeStatus === ComputerModel.TimedOut ? qsTr("The host did not come online.") : qsTr("Could not send the wake request.")
                    wrapMode: Text.Wrap
                }
                Label {
                    Layout.fillWidth: true
                    visible: !expanded && !showAdd && !pin && host && host.online && host.paired &&
                             (!host.hasDesktop || (host.busy && busyNoticeHost === host.uuid))
                    id: desktopNotice
                    text: host && host.hasDesktop ? qsTr("Another app is running on the host. Open the library to confirm which app to quit.") :
                                                     host && host.appsFailed ? qsTr("Could not load the application list.") :
                                                     host && !host.appsLoaded ? qsTr("Checking for the desktop entry…") : qsTr("Add or enable the Desktop entry on this host.")
                    wrapMode: Text.Wrap
                }
                Button {
                    visible: desktopNotice.visible && !!host && host.hasDesktop && host.busy
                    text: qsTr("Applications")
                    onClicked: showApps()
                }
            }
        }
    }
    ErrorMessageDialog {
        id: errorDialog

        // Using Setup-Guide here instead of Troubleshooting because it's likely that users
        // will arrive here by forgetting to enable GameStream or not forwarding ports.
        helpUrl: "https://github.com/moonlight-stream/moonlight-docs/wiki/Setup-Guide"
    }

    QtObject {
        id: testConnectionDialog
        property string text
        function open() {
            text = qsTr("Moonbeam is testing your network connection to determine if any required ports are blocked.")
            hostPage = "network"
        }
        function connectionTestComplete(result, blockedPorts)
        {
            if (result === -1) {
                text = qsTr("The network test could not be performed because none of Moonbeam's connection testing servers were reachable from this PC. Check your Internet connection or try again later.")
            }
            else if (result === 0) {
                text = qsTr("This network does not appear to be blocking Moonbeam. If you still have trouble connecting, check your PC's firewall settings.") + "\n\n" + qsTr("If you are trying to stream over the Internet, install the Moonlight Internet Hosting Tool on your gaming PC and run the included Internet Streaming Tester to check your gaming PC's Internet connection.")
            }
            else {
                text = qsTr("Your PC's current network connection seems to be blocking Moonbeam. Streaming over the Internet may not work while connected to this network.") + "\n\n" + qsTr("The following network ports were blocked:") + "\n"
                text += blockedPorts
            }

        }
    }

}
