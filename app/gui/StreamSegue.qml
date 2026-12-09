import QtQuick 2.0
import QtQuick.Controls 2.2
import QtQuick.Window 2.2

import SdlGamepadKeyNavigation 1.0
import Session 1.0
import SystemProperties 1.0

Item {
    property Session session
    property bool desktopCover: false
    property string appName
    property string stageText : isResume ? qsTr("Resuming %1...").arg(appName) :
                                           qsTr("Starting %1...").arg(appName)
    property bool isResume : false
    property bool quitAfter : false
    property bool started: false
    property bool cancelled: false
    property int finishResult: 0

    property int phases: 0
    property var phaseLabels: [qsTr("Handshake"), qsTr("Video"), qsTr("Audio"), qsTr("Input")]

    function cancelStart() {
        cancelled = true
        if (started && session) session.interrupt()
        else if (startSessionTimer.running) {
            startSessionTimer.stop()
            sessionReadyForDeletion()
        }
    }

    function stageStarting(stage)
    {
        // Update the spinner text
        stageText = qsTr("Connecting to %1…").arg(appName)
    }

    function stageFailed(stage, errorCode, failingPorts)
    {
        // Display the error dialog after Session::exec() returns
        streamSegueErrorDialog.text = qsTr("Starting %1 failed: Error %2").arg(stage).arg(errorCode)

        if (failingPorts) {
            streamSegueErrorDialog.text += "\n\n" + qsTr("Check your firewall and port forwarding rules for port(s): %1").arg(failingPorts)
        }
    }

    function connectionStarted()
    {
        session.saveReconnectedFps()
        // Hide the UI contents so the user doesn't
        // see them briefly when we pop off the StackView
        stageSpinner.visible = false
        stageLabel.visible = false
        hintText.visible = false

        // Hide the window now that streaming has begun
        window.visible = false
    }

    function displayLaunchError(text)
    {
        // Display the error dialog after Session::exec() returns
        streamSegueErrorDialog.text = text
        console.error(text)
    }

    function quitStarting()
    {
        stageText = qsTr("Quitting %1...").arg(appName)
        stageLabel.visible = true
        stageSpinner.visible = true
        window.visible = true
    }

    function sessionFinished(portTestResult)
    {
        finishResult = portTestResult
    }

    function leavePage(portTestResult) {
        if (portTestResult !== 0 && portTestResult !== -1 && streamSegueErrorDialog.text) {
            streamSegueErrorDialog.text += "\n\n" + qsTr("This PC's Internet connection is blocking Moonbeam. Streaming over the Internet may not work while connected to this network.")
        }

        // Re-enable GUI gamepad usage now
        SdlGamepadKeyNavigation.enable()

        // Pop the StreamSegue off the stack if this is a GUI-based app launch
        if (!quitAfter) {
            stackView.pop()
        }

        if (quitAfter && !streamSegueErrorDialog.text) {
            // If this was a CLI launch without errors, exit now
            Qt.quit()
        }
        else {
            // Show the Qt window again after streaming
            window.visible = true

            // Display any launch errors. We do this after
            // the Qt UI is visible again to prevent losing
            // focus on the dialog which would impact gamepad
            // users.
            if (streamSegueErrorDialog.text) {
                streamSegueErrorDialog.quitAfter = quitAfter
                streamSegueErrorDialog.open()
            }
        }
    }

    function sessionReadyForDeletion()
    {
        // Garbage collect the Session object since it's pretty heavyweight
        // and keeps other libraries (like SDL_TTF) around until it is deleted.
        if (session && session.reconnectRequested && !cancelled) {
            started = false
            phases = 0
            var next = session.reconnectSession()
            streamLoader.active = false
            session = next
            wireSession(false)
            window.visible = true
            stageLabel.visible = true
            stageText = qsTr("Reconnecting to %1…").arg(appName)
            streamLoader.active = true
            return
        }
        if (!quitAfter && session && Qt.platform.os === "windows") window.showStreamHint(session.latencySummary())
        session = null
        leavePage(finishResult)
        gc()
    }

    StackView.onDeactivating: {
        // Show the toolbar again when popped off the stack
        toolBar.visible = true

        // Re-enable GUI gamepad usage now
        SdlGamepadKeyNavigation.enable()
    }

    StackView.onActivated: {
        // Hide the toolbar before we start loading
        toolBar.visible = false

        wireSession(true)
        SystemProperties.waitForAsyncLoad()
        streamLoader.active = true
    }

    function wireSession(captureCover) {
        if (captureCover && window.visible && Qt.platform.os === "windows" && !SystemProperties.reducedMotion && window.background && window.width > 0) {
            var target = session
            var cover = gameCover.status === Image.Ready ? gameCover : window.background
            cover.grabToImage(function(result) {
                if (session && session === target) target.setConnectionCover(result.image)
            }, Qt.size(320, Math.max(1, Math.round(320 * window.height/window.width))))
        }
        session.stageStarting.connect(stageStarting)
        session.connectionPhaseCompleted.connect(function(phase) { phases |= (1 << phase) })
        session.stageFailed.connect(stageFailed)
        session.connectionStarted.connect(connectionStarted)
        session.displayLaunchError.connect(displayLaunchError)
        session.quitStarting.connect(quitStarting)
        session.sessionFinished.connect(sessionFinished)
        session.readyForDeletion.connect(sessionReadyForDeletion)

    }

    Timer {
        id: startSessionTimer
        onTriggered: {
            // Garbage collect QML stuff before we start streaming,
            // since we'll probably be streaming for a while and we
            // won't be able to GC during the stream.
            gc()

            // Run the streaming session to completion
            if (cancelled) { sessionReadyForDeletion(); return }
            started = true
            session.start()
        }
    }

    Loader {
        id: streamLoader
        active: false
        asynchronous: true

        onLoaded: {
            // Set the hint text. We do this here rather than
            // in the hintText control itself to synchronize
            // with Session.exec() which requires no concurrent
            // gamepad usage.
            hintText.text = qsTr("Tip:") + " " + qsTr("Press %1 to disconnect your session").arg(SdlGamepadKeyNavigation.getConnectedGamepads() > 0 ?
                                                  qsTr("Start+Select+L1+R1") : qsTr("Ctrl+Alt+Shift+Q"))

            // Stop GUI gamepad usage now
            SdlGamepadKeyNavigation.disable()

            // Initialize the session and probe for host/client capabilities
            if (!session.initialize(window)) {
                sessionFinished(0);
                sessionReadyForDeletion();
                return;
            }

            // This spinner is shown only after session.initialize() has completed
            // to prevent active animations from running during decoder probing,
            // which causes re-entrant event loop livelocks with libdecor-gtk.
            stageSpinner.visible = true

            // Don't wait unless we have toasts to display
            startSessionTimer.interval = 0

            // Display the toasts together in a vertical centered arrangement
            var yOffset = 0
            for (var i = 0; i < session.launchWarnings.length; i++) {
                var text = session.launchWarnings[i]
                console.warn(text)

                // Show the tooltip for 3 seconds
                var toast = Qt.createQmlObject('import QtQuick.Controls 2.2; ToolTip {}', parent, '')
                toast.timeout = 3000
                toast.text = text
                toast.y += yOffset
                toast.visible = true

                // Offset the next toast below the previous one
                yOffset = toast.y + toast.padding + toast.height

                // Allow an extra 500 ms for the tooltip's fade-out animation to finish
                startSessionTimer.interval = toast.timeout + 500;
            }

            // Start the timer to wait for toasts (or start the session immediately)
            startSessionTimer.start()
        }

        sourceComponent: Item {}
    }

    Image {
        id: gameCover
        anchors.fill: parent
        source: session && !desktopCover ? session.cachedCover : ""
        fillMode: Image.PreserveAspectCrop
        opacity: 0.28
    }

    GlassSurface {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.min(44,parent.height*.12)
        width: Math.min(parent.width-24, Math.max(300, stages.implicitWidth+32))
        height: 56; radius: 28
        Row {
            id: stages
            anchors.centerIn: parent; spacing: 12
            Repeater {
                model: phaseLabels
                Label { text: ((phases & (1<<index)) ? "✓ " : "") + modelData; font.pixelSize: 14; color: (phases & (1<<index)) ? "#13704d" : "#44596e" }
            }
        }
    }
    Column {
        anchors.centerIn: parent; spacing: 8
        BusyIndicator { id: stageSpinner; anchors.horizontalCenter: parent.horizontalCenter; height: 36; width: 36; running: visible; visible: false }
        Label { id: stageLabel; anchors.horizontalCenter: parent.horizontalCenter; text: stageText; font.pixelSize: 22; font.weight: Font.DemiBold }
        Label { id: hintText; anchors.horizontalCenter: parent.horizontalCenter; color: "#44596e"; font.pixelSize: 13 }
    }
}
