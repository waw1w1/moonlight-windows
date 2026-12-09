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
    property string pairingPin: ""
    property string pairError: ""
    property bool expanded: false
    property string wakeMessage: ""
    Timer { id: wakeNotice; interval: 4000; onTriggered: pcGrid.wakeMessage = "" }
    property bool addingHost: false
    property bool addPending: false
    property string addMessage: ""
    property string managingUuid: ""
    onExpandedChanged: if (!expanded) { managingUuid = ""; addingHost = false }
    onManagingUuidChanged: {
        desktopOptions.host = ""
        management.detailsOpen = management.networkOpen = false
        management.armed = ""
        management.message = ""
    }

    function openAddHost() {
        if (pairingPin) return
        managingUuid = ""
        expanded = true
        addingHost = true
        if (!addPending) {
            addressField.clear()
            addMessage = ""
        }
        Qt.callLater(function() { addressField.forceActiveFocus() })
    }
    function leaveAddHost() {
        addingHost = false
        if (!activeHost) expanded = false
        Qt.callLater(function() { (expanded ? addHost : hostSelector).forceActiveFocus() })
    }
    function submitAddress() {
        if (addPending) return
        var addr = addressField.text.trim().replace(/[。．]/g, ".").replace(/：/g, ":")
        if (!addr) { addMessage = qsTr("Enter the IP address of your host PC:"); return }
        addressField.text = addr
        addPending = true
        addMessage = qsTr("Checking host address…")
        ComputerManager.addNewHostManually(addr)
    }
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
        pairError = ""
        selectedUuid = host.uuid
        computerModel.selectHost(host.uuid)
        activeHost = host
        expanded = false
        connectButton.forceActiveFocus()
    }
    Keys.onEscapePressed: function(event) {
        if (!expanded) { event.accepted = false; return }
        if (addingHost) { leaveAddHost(); return }
        if (management.detailsOpen || management.networkOpen) { management.detailsOpen = management.networkOpen = false; manageBack.forceActiveFocus(); return }
        if (desktopOptions.host) { desktopOptions.close(); return }
        if (managingUuid) { managingUuid = ""; if (activeHost) activeHost.forceActiveFocus() }
        else { expanded = false; hostSelector.forceActiveFocus() }
    }
    // Note: Any initialization done here that is critical for streaming must
    // also be done in CliStartStreamSegue.qml, since this code does not run
    // for command-line initiated streams.
    StackView.onActivated: Qt.callLater(restoreHost)

    Connections {
        target: ComputerManager
        function onComputerAddCompleted(success, detectedPortBlocking) {
            if (pcGrid.addPending || pcGrid.StackView.status === StackView.Active)
                pcGrid.addComplete(success, detectedPortBlocking)
        }
    }

    function pairingComplete(error)
    {
        pairingPin = ""
        pairError = error === undefined || error === null ? "" : String(error)
    }

    function addComplete(success, detectedPortBlocking)
    {
        if (addPending) {
            addPending = false
            if (!addingHost) return
            if (success) {
                expanded = false
                Qt.callLater(function() { hostSelector.forceActiveFocus() })
            } else {
                addMessage = qsTr("Unable to connect to the specified PC.")
                if (detectedPortBlocking) addMessage += " " + qsTr("Check your firewall and network settings.")
                addressField.forceActiveFocus()
            }
            return
        }
        if (!success) {
            errorDialog.text = qsTr("Unable to connect to the specified PC.")

            if (detectedPortBlocking) {
                errorDialog.text += "\n\n" + qsTr("This PC's Internet connection is blocking Moonbeam. Streaming over the Internet may not work while connected to this network.")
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
        model.wakeFinished.connect(function(uuid, message) {
            if ((activeHost && activeHost.uuid === uuid) || managingUuid === uuid) {
                wakeMessage = message
                wakeNotice.restart()
            }
        })
        model.connectionTestCompleted.connect(management.connectionTestComplete)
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
            readonly property int inset: pcGrid.height > pcGrid.width ? 16 : 22
            height: cardContent.height + inset * 2
            radius: 31
            tint: "#20ffffff"
            Column {
                id: cardContent
                x: card.inset; y: card.inset; width: parent.width - 2 * card.inset; spacing: 12
                GlassButton {
                    id: hostSelector
                    objectName: "hostSelector"
                    width: parent.width; height: 68
                    corner: expanded ? 23 : 19
                    enabled: !pcGrid.pairingPin
                    focus: true
                    topInset: 0; bottomInset: 0
                    Accessible.name: activeHost ? activeHost.hostName : qsTr("Add PC manually")
                    onClicked: {
                        if (expanded && addingHost) { expanded = false; return }
                        if (!activeHost) openAddHost()
                        else { expanded = !expanded; if (expanded) Qt.callLater(function() { if (activeHost) activeHost.forceActiveFocus() }) }
                    }
                    Keys.onDownPressed: (addingHost ? addressField : expanded && activeHost ? activeHost : connectButton).forceActiveFocus()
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
                                visible: !!activeHost
                                spacing: 6
                                Rectangle { width: 8; height: 8; radius: 4; color: activeHost && activeHost.online ? "#13704d" : "#8695a0" }
                                Label { text: activeHost ? activeHost.statusText : (StreamingPreferences.enableMdns ? qsTr("Discovering on the local network") : qsTr("Automatic discovery is off")); color: "#44596e"; font.pixelSize: 13 }
                            }
                        }
                        Label { text: expanded ? "⌃" : "⌄"; color: "#44596e"; font.pixelSize: 20 }
                    }
                }
                Flickable {
                    id: hostScroller
                    width: parent.width
                    height: expanded ? Math.min(hostList.implicitHeight, Math.max(92, pcGrid.height * .53)) : 0
                    contentWidth: width
                    contentHeight: hostList.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    flickableDirection: Flickable.VerticalFlick
                    ScrollBar.vertical: ScrollBar {}
                    onVisibleChanged: if (!visible) contentY = 0
                    Connections {
                        target: window
                        function onActiveFocusItemChanged() {
                            var item = window.activeFocusItem
                            for (var node = item; node; node = node.parent) {
                                if (node !== hostList) continue
                                var top = item.mapToItem(hostList, 0, 0).y
                                var y = Math.min(hostScroller.contentY, top)
                                hostScroller.contentY = Math.max(0, Math.min(hostScroller.contentHeight-hostScroller.height,
                                            Math.max(y, top + item.height - hostScroller.height)))
                                break
                            }
                        }
                    }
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
                            property string detailsText: model.details
                            property bool checking: model.statusUnknown
                            property bool appsFailed: model.appListFailed
                            property bool appsLoaded: model.appListLoaded
                            property int desktopEntry: model.desktopId
                            property int runningApp: model.runningId
                            property string appName: model.runningName
                            property int wakeState: model.wakeState
                            property string wakeLabel: wakeState === 1 ? qsTr("Sending wake request…") : wakeState === 2 ? qsTr("Waiting for host…") : qsTr("Wake PC")
                            property bool online: model.online
                            property bool paired: model.paired
                            property bool supportsSuper: model.supportsSuperScreen
                            property bool wakeable: model.wakeable
                            property string statusText: model.statusUnknown ? qsTr("Checking status…") :
                                !online ? qsTr("Offline") : paired ? qsTr("Online · Paired") : qsTr("Online · Pairing required")
                            visible: !pcGrid.managingUuid && !pcGrid.addingHost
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
                                management.networkOpen = true
                                if (!management.networkPending) {
                                    management.networkPending = true
                                    management.networkResult = ""
                                    computerModel.testConnectionForComputer(index)
                                }
                                manageBack.forceActiveFocus()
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
                                management.detailsOpen = true
                                manageBack.forceActiveFocus()
                            }
                            function connectDesktop() {
                                if (model.online) {
                                    if (!model.serverSupported) {
                                        errorDialog.text = qsTr("The version of GeForce Experience on %1 is not supported by this build of Moonbeam. You must update Moonbeam to stream from %1.").arg(model.name)
                                        errorDialog.helpText = ""
                                        errorDialog.open()
                                    }
                                    else if (model.paired) {
                                        if (model.appListFailed) {
                                            computerModel.retryApps(index)
                                        } else if (!model.desktopId) {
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
                                        pcGrid.pairError = ""
                                        pcGrid.pairingPin = pin
                                        computerModel.pairComputer(index, pin)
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
                        property bool detailsOpen: false
                        property bool networkOpen: false
                        property bool networkPending: false
                        property string networkResult: ""
                        function connectionTestComplete(result, blockedPorts)
                        {
                            if (result === -1) {
                                networkResult = qsTr("The network test could not be performed because none of Moonbeam's connection testing servers were reachable from this PC. Check your Internet connection or try again later.")
                            }
                            else if (result === 0) {
                                networkResult = qsTr("This network does not appear to be blocking Moonbeam. If you still have trouble connecting, check your PC's firewall settings.") + "\n\n" + qsTr("If you are trying to stream over the Internet, install the Moonlight Internet Hosting Tool on your gaming PC and run the included Internet Streaming Tester to check your gaming PC's Internet connection.")
                            }
                            else {
                                networkResult = qsTr("Your PC's current network connection seems to be blocking Moonbeam. Streaming over the Internet may not work while connected to this network.") + "\n\n" + qsTr("The following network ports were blocked:") + "\n"
                                networkResult += blockedPorts
                            }

                            networkPending = false
                        }
                        property string armed: ""
                        property string pending: ""
                        property string message: ""
                        Timer { id: disarm; interval: 4000; onTriggered: management.armed = "" }
                        Connections {
                            target: pcGrid.computerModel
                            function onHostActionFinished(uuid, message) {
                                management.pending = ""
                                if (pcGrid.managingUuid === uuid) management.message = message
                            }
                        }
                        function confirmAction(action, appId) {
                            if (!managed || pending) return
                            var key = managed.uuid + "/" + action + "/" + appId
                            if (armed !== key) {
                                armed = key
                                message = ""
                                disarm.restart()
                                return
                            }
                            disarm.stop()
                            armed = ""
                            pending = managed.uuid
                            computerModel.runHostAction(managed.uuid, action, appId)
                        }
                        GlassButton {
                            id: manageBack
                            width: parent.width
                            text: management.networkOpen ? "‹   " + qsTr("Test Network") : management.detailsOpen ? "‹   " + qsTr("View Details") : desktopOptions.host ? "‹   " + qsTr("Super Screen") : management.managed ? "‹   " + management.managed.hostName : ""
                            onClicked: { if (management.detailsOpen || management.networkOpen) { management.detailsOpen = management.networkOpen = false; return }; if (desktopOptions.host) { desktopOptions.close(); return }; var old = management.managed; managingUuid = ""; if (old) old.forceActiveFocus() }
                        }
                        GlassButton {
                            width: parent.width
                            visible: !management.detailsOpen && !management.networkOpen && !desktopOptions.host && !!management.managed && management.managed.online && management.managed.paired && management.managed.runningApp > 0
                            enabled: !management.pending
                            property int appId: management.managed ? management.managed.runningApp : 0
                            property bool armed: management.managed ? management.armed === management.managed.uuid + "/" + ComputerModel.QuitApplication + "/" + appId : false
                            text: armed ? qsTr("Press again to quit · Unsaved work may be lost") : qsTr("Quit %1").arg(management.managed ? management.managed.appName : "")
                            onClicked: management.confirmAction(ComputerModel.QuitApplication, appId)
                        }
                        GlassButton {
                            width: parent.width
                            visible: !management.detailsOpen && !management.networkOpen && !desktopOptions.host && !!management.managed && management.managed.online && management.managed.paired
                            enabled: !management.pending
                            property bool armed: management.managed ? management.armed === management.managed.uuid + "/" + ComputerModel.UnpairHost + "/0" : false
                            text: armed ? qsTr("Press again to unpair") : qsTr("Unpair host")
                            onClicked: management.confirmAction(ComputerModel.UnpairHost, 0)
                        }
                        Label {
                            width: parent.width; wrapMode: Text.Wrap
                            visible: !management.detailsOpen && !management.networkOpen && !desktopOptions.host && !!management.message
                            text: management.message
                        }
                        Repeater {
                            model: [
                                { label: qsTr("Super Screen"), action: "configureDesktop" },
                                { label: qsTr("View All Apps"), action: "openApps" },
                                { label: qsTr("Wake PC"), action: "wakeHost" },
                                { label: qsTr("Test Network"), action: "testNetwork" },
                                { label: qsTr("Rename PC"), action: "renameHost" },
                                { label: qsTr("Delete PC"), action: "deleteHost" },
                                { label: qsTr("View Details"), action: "showDetails" }
                            ]
                            delegate: GlassButton {
                                width: parent.width; text: modelData.action === "wakeHost" && management.managed ? management.managed.wakeLabel : modelData.label
                                enabled: modelData.action !== "wakeHost" || !management.managed || !management.managed.wakeState
                                visible: !management.detailsOpen && !management.networkOpen && !desktopOptions.host && !!management.managed && (index === 0 ? management.managed.online && management.managed.paired && (management.managed.supportsSuper || computerModel.desktopSettings(management.managed.uuid).enabled) : index === 1 ? management.managed.online && management.managed.paired :
                                         index === 2 ? !management.managed.online && management.managed.wakeable : true)
                                onClicked: if (management.managed) management.managed[modelData.action]()
                            }
                        }
                        Label {
                            visible: management.detailsOpen || management.networkOpen
                            width: parent.width
                            padding: 10
                            wrapMode: Text.WrapAnywhere
                            textFormat: Text.PlainText
                            text: management.networkOpen ? (management.networkPending ? qsTr("Moonbeam is testing your network connection to determine if any required ports are blocked.") + "\n\n" + qsTr("This may take a few seconds…") : management.networkResult) : management.managed ? management.managed.detailsText : ""
                        }
                        ColumnLayout {
                            id: desktopOptions
                            property string host
                            width: parent.width
                            visible: !!host
                            function close() { host = ""; manageBack.forceActiveFocus() }
                            function configure(uuid) {
                                host = uuid
                                var s = computerModel.desktopSettings(uuid)
                                superEnabled.checked = s.enabled
                                mode.currentIndex = mode.codes.indexOf(s.mode)
                                deskWidth.value = s.width
                                deskHeight.value = s.height
                                hz.value = s.hz
                                Qt.callLater(function() { superEnabled.forceActiveFocus() })
                            }
                            SettingSwitch { id: superEnabled; Layout.fillWidth: true; text: qsTr("Super Screen for this host") }
                            ComboBox { id: mode; Layout.fillWidth: true; property var codes: ["host", "client", "custom"]; model: [qsTr("Follow host display"), qsTr("Follow client display"), qsTr("Custom")]; enabled: superEnabled.checked }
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
                            GlassButton {
                                Layout.fillWidth: true
                                text: qsTr("Save")
                                onClicked: {
                                    computerModel.saveDesktopSettings(desktopOptions.host, superEnabled.checked, mode.codes[mode.currentIndex],
                                                                      deskWidth.value, deskHeight.value, hz.value)
                                    desktopOptions.close()
                                }
                            }
                        }
                    }
                    GlassButton { id: addHost; visible: !pcGrid.managingUuid && !pcGrid.addingHost; width: parent.width; text: qsTr("Add PC manually"); onClicked: openAddHost() }
                    Column {
                        width: parent.width; spacing: 6; visible: pcGrid.addingHost
                        GlassButton { width: parent.width; text: "‹   " + qsTr("Add PC manually"); onClicked: leaveAddHost() }
                        TextField {
                            id: addressField
                            objectName: "manualHostAddress"
                            width: parent.width; height: 52; leftPadding: 14; rightPadding: 14
                            readOnly: pcGrid.addPending
                            placeholderText: qsTr("Enter the IP address of your host PC:")
                            background: GlassSurface { radius: 18; focused: addressField.activeFocus }
                            onTextEdited: pcGrid.addMessage = ""
                            onAccepted: submitAddress()
                        }
                        Label { width: parent.width; visible: !!pcGrid.addMessage; text: pcGrid.addMessage; wrapMode: Text.Wrap }
                        GlassButton { width: parent.width; enabled: !pcGrid.addPending; text: qsTr("Add PC manually"); onClicked: submitAddress() }
                    }
                }
                }
                GlassButton {
                    id: connectButton
                    objectName: "connectDesktopButton"
                    width: parent.width; height: 54; visible: !expanded
                    topInset: 0; bottomInset: 0
                    tint: enabled ? "#5584d2e6" : "#0fffffff"
                    enabled: !!pairingPin || !activeHost || (!activeHost.checking && (activeHost.online ? !activeHost.paired || activeHost.appsFailed || activeHost.desktopEntry > 0 : activeHost.wakeable && !activeHost.wakeState))
                    text: pcGrid.pairingPin ? qsTr("Cancel pairing") : !activeHost ? qsTr("Add PC manually") : !activeHost.online ? activeHost.wakeLabel :
                          activeHost.paired && activeHost.appsFailed ? qsTr("Retry") : activeHost.paired ? qsTr("Connect to desktop") + (enabled ? "  ›" : "") : qsTr("Pair host")
                    onClicked: { if (pcGrid.pairingPin) computerModel.cancelPairing(); else if (activeHost) activeHost.connectDesktop(); else openAddHost() }
                    Keys.onUpPressed: hostSelector.forceActiveFocus()
                }
                Label {
                    visible: pcGrid.wakeMessage.length > 0
                    width: parent.width; wrapMode: Text.Wrap
                    text: pcGrid.wakeMessage; color: "#44596e"; font.pixelSize: 15
                }
                Label {
                    visible: !expanded && (!!pcGrid.pairingPin || !!pcGrid.pairError)
                    width: parent.width; wrapMode: Text.Wrap
                    color: "#44596e"; font.pixelSize: 15
                    text: pcGrid.pairingPin ? qsTr("Enter this PIN on your host PC: %1").arg(pcGrid.pairingPin) : pcGrid.pairError
                }
                Label {
                    visible: !expanded && !!activeHost && activeHost.online && activeHost.paired && (activeHost.appsFailed || !activeHost.desktopEntry)
                    width: parent.width
                    wrapMode: Text.Wrap
                    font.pixelSize: 13
                    color: "#44596e"
                    text: activeHost && activeHost.appsFailed ? qsTr("Could not load the application list.") :
                          activeHost && !activeHost.appsLoaded ? qsTr("Checking for the desktop entry…") :
                          qsTr("No desktop entry is available. Check the host application list.")
                }
            }
        }
    }

    function launchDesktop(uuid, id, confirmed) {
        var session = computerModel.desktopSession(uuid, id, confirmed)
        if (session) stackView.push(Qt.resolvedUrl("StreamSegue.qml"), {session: session, desktopCover: true, appName: qsTr("Desktop")})
    }

    NavigableMessageDialog {
        id: replaceDialog
        property string host
        property int desktop
        property int running
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: launchDesktop(host, desktop, running)
    }

    ErrorMessageDialog {
        id: errorDialog

        // Using Setup-Guide here instead of Troubleshooting because it's likely that users
        // will arrive here by forgetting to enable GameStream or not forwarding ports.
        helpUrl: "https://github.com/moonlight-stream/moonlight-docs/wiki/Setup-Guide"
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

}
