import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.3

import ComputerModel 1.0

import ComputerManager 1.0
import StreamingPreferences 1.0
import SystemProperties 1.0
import SdlGamepadKeyNavigation 1.0

FocusScope {
    id: pcGrid
    focus: true
    objectName: qsTr("Computers")
    property ComputerModel computerModel: createModel()
    property string selectedUuid: computerModel ? computerModel.selectedHost() : ""
    property var activeHost: null
    property bool expanded: false
    property string managingUuid: ""
    onExpandedChanged: if (!expanded) managingUuid = ""

    function restoreHost() {
        var first = null
        for (var i = 0; i < hosts.count; ++i) {
            var host = hosts.itemAt(i)
            if (!host) continue
            if (!first) first = host
            if (host.uuid === selectedUuid) { activeHost = host; return }
        }
        activeHost = first
    }
    function chooseHost(host) {
        selectedUuid = host.uuid
        computerModel.selectHost(host.uuid)
        activeHost = host
        expanded = false
        connectButton.forceActiveFocus()
    }
    Keys.onEscapePressed: function(event) {
        if (!expanded) { event.accepted = false; return }
        if (managingUuid) { managingUuid = ""; if (activeHost) activeHost.forceActiveFocus() }
        else { expanded = false; hostSelector.forceActiveFocus() }
    }
    // Note: Any initialization done here that is critical for streaming must
    // also be done in CliStartStreamSegue.qml, since this code does not run
    // for command-line initiated streams.
    StackView.onActivated: {
        // Setup signals on CM
        ComputerManager.computerAddCompleted.connect(addComplete)

        Qt.callLater(restoreHost)
    }

    StackView.onDeactivating: {
        ComputerManager.computerAddCompleted.disconnect(addComplete)
    }

    function pairingComplete(error)
    {
        // Close the PIN dialog
        pairDialog.close()

        // Display a failed dialog if we got an error
        if (error !== undefined) {
            errorDialog.text = error
            errorDialog.helpText = ""
            errorDialog.open()
        }
    }

    function addComplete(success, detectedPortBlocking)
    {
        if (!success) {
            errorDialog.text = qsTr("Unable to connect to the specified PC.")

            if (detectedPortBlocking) {
                errorDialog.text += "\n\n" + qsTr("This PC's Internet connection is blocking Moonlight. Streaming over the Internet may not work while connected to this network.")
            }
            else {
                errorDialog.helpText = qsTr("Click the Help button for possible solutions.")
            }

            errorDialog.open()
        }
    }

    function createModel()
    {
        var model = Qt.createQmlObject('import ComputerModel 1.0; ComputerModel {}', pcGrid, '')
        model.initialize(ComputerManager)
        model.pairingCompleted.connect(pairingComplete)
        model.connectionTestCompleted.connect(testConnectionDialog.connectionTestComplete)
        return model
    }

    Flickable {
        anchors.fill: parent
        clip: true
        contentHeight: Math.max(height, card.y + card.height + 24)
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        GlassSurface {
            id: card
            x: (parent.width - width) / 2
            y: Math.max(14, Math.min(122, pcGrid.height * (pcGrid.height > pcGrid.width ? .13 : .18)))
            width: Math.min(470, pcGrid.width - 40)
            height: cardContent.height + 28
            radius: 31
            tint: "#20ffffff"
            clip: true
            Column {
                id: cardContent
                x: 14; y: 14; width: parent.width - 28; spacing: 10
                GlassButton {
                    id: hostSelector
                    objectName: "hostSelector"
                    width: parent.width; height: 68
                    focus: true
                    Accessible.name: activeHost ? activeHost.hostName : qsTr("Add PC manually")
                    onClicked: {
                        if (!activeHost) addPcDialog.open()
                        else { expanded = !expanded; if (expanded) Qt.callLater(function() { if (activeHost) activeHost.forceActiveFocus() }) }
                    }
                    Keys.onDownPressed: (expanded && activeHost ? activeHost : connectButton).forceActiveFocus()
                    contentItem: RowLayout {
                        spacing: 12
                        GlassSurface {
                            Layout.preferredWidth: 42; Layout.preferredHeight: 42; radius: 13; tint: "#25a5d7e7"
                            Rectangle {
                                anchors.centerIn: parent; width: 23; height: 16; radius: 3
                                color: "transparent"; border.color: "#44596e"; border.width: 2
                                Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: parent.height + 2; width: 13; height: 2; color: "#44596e" }
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true; spacing: 2
                            Label { Layout.fillWidth: true; elide: Text.ElideRight; font.pixelSize: 17; font.weight: Font.DemiBold; text: activeHost ? activeHost.hostName : qsTr("Searching for hosts…") }
                            RowLayout {
                                spacing: 6
                                Rectangle { width: 8; height: 8; radius: 4; color: activeHost && activeHost.online ? "#13704d" : "#8695a0" }
                                Label { text: activeHost ? activeHost.statusText : (StreamingPreferences.enableMdns ? qsTr("Discovering on the local network") : qsTr("Automatic discovery is off")); color: "#44596e"; font.pixelSize: 13 }
                            }
                        }
                        Label { text: expanded ? "⌃" : "⌄"; color: "#44596e"; font.pixelSize: 20 }
                    }
                }
                Item {
                    width: parent.width
                    height: expanded ? hostList.implicitHeight : 0
                    clip: true
                    visible: height > 0
                    Behavior on height {
                        enabled: !SystemProperties.reducedMotion
                        NumberAnimation { duration: 350; easing.type: Easing.BezierSpline; easing.bezierCurve: [.26,.08,.24,1,1,1] }
                    }
                    Column {
                    id: hostList
                    width: parent.width; spacing: 6
                    enabled: expanded
                    opacity: expanded ? 1 : 0
                    Behavior on opacity { NumberAnimation { duration: SystemProperties.reducedMotion ? 0 : 180 } }
                    Repeater {
                        id: hosts
                        model: computerModel
                        onItemAdded: Qt.callLater(restoreHost)
                        onItemRemoved: function(index, item) { if (item && item.uuid === managingUuid) managingUuid = ""; Qt.callLater(restoreHost) }
                        delegate: GlassButton {
                            id: hostRow
                            property string uuid: model.hostUuid
                            property string hostName: model.name
                            property bool online: model.online
                            property bool paired: model.paired
                            property bool wakeable: model.wakeable
                            property string statusText: model.statusUnknown ? qsTr("Checking status…") :
                                !online ? qsTr("Offline") : paired ? qsTr("Online · Paired") : qsTr("Online · Pairing required")
                            visible: !pcGrid.managingUuid
                            function manageHost() {
                                pcGrid.managingUuid = uuid
                                Qt.callLater(function() { manageBack.forceActiveFocus() })
                            }
                            width: parent.width; height: 64
                            tint: pcGrid.activeHost === this ? "#2984d2e6" : "#20ffffff"
                            text: hostName + "   ·   " + statusText
                            rightPadding: 60
                            onClicked: chooseHost(this)
                            onPressAndHold: manageHost()
                            Keys.onMenuPressed: manageHost()
                            Keys.onDownPressed: (hosts.itemAt(index+1) || addHost).forceActiveFocus()
                            Keys.onUpPressed: (hosts.itemAt(index-1) || hostSelector).forceActiveFocus()
                            Keys.onRightPressed: manage.forceActiveFocus()
                            GlassButton {
                                id: manage
                                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; anchors.rightMargin: 8
                                width: 48; height: 48; corner: 24; text: "⋯"
                                Accessible.name: qsTr("Manage host")
                                onClicked: hostRow.manageHost()
                                Keys.onLeftPressed: hostRow.forceActiveFocus()
                            }
                            function configureDesktop() { desktopOptions.configure(model.hostUuid) }
                            function openApps() {
                                var component = Qt.createComponent("AppView.qml")
                                var appView = component.createObject(stackView, {"computerIndex": index, "objectName": model.name, "showHiddenGames": true})
                                stackView.push(appView)
                            }
                            function wakeHost() { computerModel.wakeComputer(index) }
                            function testNetwork() {
                                computerModel.testConnectionForComputer(index)
                                testConnectionDialog.open()
                            }
                            function renameHost() {
                                renamePcDialog.pcIndex = index
                                renamePcDialog.originalName = model.name
                                renamePcDialog.open()
                            }
                            function deleteHost() {
                                deletePcDialog.pcIndex = index
                                deletePcDialog.pcName = model.name
                                deletePcDialog.open()
                            }
                            function showDetails() {
                                showPcDetailsDialog.pcDetails = model.details
                                showPcDetailsDialog.open()
                            }
                            function connectDesktop() {
                                if (model.online) {
                                    if (!model.serverSupported) {
                                        errorDialog.text = qsTr("The version of GeForce Experience on %1 is not supported by this build of Moonlight. You must update Moonlight to stream from %1.").arg(model.name)
                                        errorDialog.helpText = ""
                                        errorDialog.open()
                                    }
                                    else if (model.paired) {
                                        if (!model.desktopId) {
                                            errorDialog.text = qsTr("No desktop entry is available. Check the host application list.")
                                            errorDialog.helpText = ""
                                            errorDialog.open()
                                        } else if (model.runningId && model.runningId !== model.desktopId) {
                                            replaceDialog.host = model.hostUuid
                                            replaceDialog.desktop = model.desktopId
                                            replaceDialog.running = model.runningId
                                            replaceDialog.text = qsTr("Quit %1 and connect to the desktop? Unsaved work may be lost.").arg(model.runningName)
                                            replaceDialog.open()
                                        } else {
                                            launchDesktop(model.hostUuid, model.desktopId, 0)
                                        }
                                    }
                                    else {
                                        var pin = computerModel.generatePinString()

                                        // Kick off pairing in the background
                                        computerModel.pairComputer(index, pin)

                                        // Display the pairing dialog
                                        pairDialog.pin = pin
                                        pairDialog.open()
                                    }
                                } else if (!model.online) {
                                    // Using open() here because it may be activated by keyboard
                                    if (model.wakeable) computerModel.wakeComputer(index)
                                }
                            }
                        }
                    }
                    Column {
                        id: management
                        width: parent.width; spacing: 6; visible: managed !== null
                        property var managed: {
                            if (!pcGrid.managingUuid) return null
                            for (var i = 0; i < hosts.count; ++i) {
                                var item = hosts.itemAt(i)
                                if (item && item.uuid === pcGrid.managingUuid) return item
                            }
                            return null
                        }
                        GlassButton {
                            id: manageBack
                            width: parent.width
                            text: management.managed ? "‹   " + management.managed.hostName : ""
                            onClicked: { var old = management.managed; managingUuid = ""; if (old) old.forceActiveFocus() }
                        }
                        Repeater {
                            model: [
                                { label: qsTr("Desktop settings"), action: "configureDesktop" },
                                { label: qsTr("View All Apps"), action: "openApps" },
                                { label: qsTr("Wake PC"), action: "wakeHost" },
                                { label: qsTr("Test Network"), action: "testNetwork" },
                                { label: qsTr("Rename PC"), action: "renameHost" },
                                { label: qsTr("Delete PC"), action: "deleteHost" },
                                { label: qsTr("View Details"), action: "showDetails" }
                            ]
                            delegate: GlassButton {
                                width: parent.width; text: modelData.label
                                visible: management.managed && (index === 1 ? management.managed.online && management.managed.paired :
                                         index === 2 ? !management.managed.online && management.managed.wakeable : true)
                                onClicked: if (management.managed) management.managed[modelData.action]()
                            }
                        }
                    }
                    GlassButton { id: addHost; visible: !pcGrid.managingUuid; width: parent.width; text: qsTr("Add PC manually"); onClicked: addPcDialog.open() }
                }
                }
                GlassButton {
                    id: connectButton
                    objectName: "connectDesktopButton"
                    width: parent.width; height: 54; visible: !expanded
                    tint: "#5584d2e6"
                    enabled: !activeHost || activeHost.online || activeHost.wakeable
                    text: !activeHost ? qsTr("Add PC manually") : !activeHost.online ? qsTr("Wake PC") :
                          activeHost.paired ? qsTr("Connect to desktop") : qsTr("Pair host")
                    onClicked: { if (activeHost) activeHost.connectDesktop(); else addPcDialog.open() }
                    Keys.onUpPressed: hostSelector.forceActiveFocus()
                }
            }
        }
    }

    function launchDesktop(uuid, id, confirmed) {
        var session = computerModel.desktopSession(uuid, id, confirmed)
        if (session) stackView.push(Qt.resolvedUrl("StreamSegue.qml"), {session: session, appName: qsTr("Desktop")})
    }

    NavigableMessageDialog {
        id: replaceDialog
        property string host
        property int desktop
        property int running
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: launchDesktop(host, desktop, running)
    }

    NavigableDialog {
        id: desktopOptions
        property string host
        title: qsTr("Desktop settings")
        standardButtons: Dialog.Ok | Dialog.Cancel
        function configure(uuid) {
            host = uuid
            var s = computerModel.desktopSettings(uuid)
            superEnabled.checked = s.enabled
            mode.currentIndex = mode.codes.indexOf(s.mode)
            deskWidth.value = s.width
            deskHeight.value = s.height
            hz.value = s.hz
            open()
        }
        onAccepted: computerModel.saveDesktopSettings(host, superEnabled.checked, mode.codes[mode.currentIndex],
                                                       deskWidth.value, deskHeight.value, hz.value)
        ColumnLayout {
            CheckBox { id: superEnabled; text: qsTr("Super Screen for this host") }
            ComboBox { id: mode; property var codes: ["host", "client", "custom"]; model: [qsTr("Follow host display"), qsTr("Follow client display"), qsTr("Custom")]; enabled: superEnabled.checked }
            RowLayout {
                visible: superEnabled.checked && mode.currentIndex === 2
                SpinBox { id: deskWidth; from: 1; to: 16384; editable: true }
                Label { text: "×" }
                SpinBox { id: deskHeight; from: 1; to: 16384; editable: true }
            }
            RowLayout {
                enabled: superEnabled.checked
                Label { text: qsTr("Refresh rate / target FPS") }
                SpinBox { id: hz; from: 1; to: 1000; editable: true }
            }
        }
    }

    ErrorMessageDialog {
        id: errorDialog

        // Using Setup-Guide here instead of Troubleshooting because it's likely that users
        // will arrive here by forgetting to enable GameStream or not forwarding ports.
        helpUrl: "https://github.com/moonlight-stream/moonlight-docs/wiki/Setup-Guide"
    }

    NavigableMessageDialog {
        id: pairDialog
        closePolicy: Popup.CloseOnEscape

        // don't allow edits to the rest of the window while open
        property string pin : "0000"
        text:qsTr("Please enter %1 on your host PC. This dialog will close when pairing is completed.").arg(pin)+"\n\n"+
             qsTr("If your host PC is running Sunshine, navigate to the Sunshine web UI to enter the PIN.")
        standardButtons: Dialog.Cancel
        onRejected: {
            // FIXME: We should interrupt pairing here
        }
    }

    NavigableMessageDialog {
        id: deletePcDialog
        // don't allow edits to the rest of the window while open
        property int pcIndex : -1
        property string pcName : ""
        text: qsTr("Are you sure you want to remove '%1'?").arg(pcName)
        standardButtons: Dialog.Yes | Dialog.No

        onAccepted: {
            computerModel.deleteComputer(pcIndex)
        }
    }

    NavigableMessageDialog {
        id: testConnectionDialog
        closePolicy: Popup.CloseOnEscape
        standardButtons: Dialog.Ok

        onAboutToShow: {
            testConnectionDialog.text = qsTr("Moonlight is testing your network connection to determine if any required ports are blocked.") + "\n\n" + qsTr("This may take a few seconds…")
            showSpinner = true
        }

        function connectionTestComplete(result, blockedPorts)
        {
            if (result === -1) {
                text = qsTr("The network test could not be performed because none of Moonlight's connection testing servers were reachable from this PC. Check your Internet connection or try again later.")
                imageSrc = "qrc:/res/baseline-warning-24px.svg"
            }
            else if (result === 0) {
                text = qsTr("This network does not appear to be blocking Moonlight. If you still have trouble connecting, check your PC's firewall settings.") + "\n\n" + qsTr("If you are trying to stream over the Internet, install the Moonlight Internet Hosting Tool on your gaming PC and run the included Internet Streaming Tester to check your gaming PC's Internet connection.")
                imageSrc = "qrc:/res/baseline-check_circle_outline-24px.svg"
            }
            else {
                text = qsTr("Your PC's current network connection seems to be blocking Moonlight. Streaming over the Internet may not work while connected to this network.") + "\n\n" + qsTr("The following network ports were blocked:") + "\n"
                text += blockedPorts
                imageSrc = "qrc:/res/baseline-error_outline-24px.svg"
            }

            // Stop showing the spinner and show the image instead
            showSpinner = false
        }
    }

    NavigableDialog {
        id: renamePcDialog
        property string label: qsTr("Enter the new name for this PC:")
        property string originalName
        property int pcIndex : -1;

        standardButtons: Dialog.Ok | Dialog.Cancel

        onOpened: {
            // Force keyboard focus on the textbox so keyboard navigation works
            editText.forceActiveFocus()
        }

        onClosed: {
            editText.clear()
        }

        onAccepted: {
            if (editText.text) {
                computerModel.renameComputer(pcIndex, editText.text)
            }
        }

        ColumnLayout {
            Label {
                text: renamePcDialog.label
                font.bold: true
            }

            TextField {
                id: editText
                placeholderText: renamePcDialog.originalName
                Layout.fillWidth: true
                focus: true

                Keys.onReturnPressed: {
                    renamePcDialog.accept()
                }

                Keys.onEnterPressed: {
                    renamePcDialog.accept()
                }
            }
        }
    }

    NavigableMessageDialog {
        id: showPcDetailsDialog
        property string pcDetails : "";
        text: showPcDetailsDialog.pcDetails
        imageSrc: "qrc:/res/baseline-help_outline-24px.svg"
        standardButtons: Dialog.Ok
    }

}
