import QtQuick 2.13
import QtQuick.Controls 2.2
import QtQuick.Window 2.13

import SdlGamepadKeyNavigation 1.0
import Session 1.0
import SystemProperties 1.0

Item {
    id: segue
    property string failureText
    property Session retrySession
    property Session session
    property string latencyMessage
    property string appName
    property int completedSteps: 0
    property bool isResume: false
    property bool reconnecting: false
    property bool quitting: false
    property bool waitingForFrame: false
    property bool desktopCover: false
    property bool leavingVideoWindow: false
    property bool leaveTransitionDone: false
    property bool leaveRequested: false
    property bool returnHome: false
    property var leavingArtwork: ({})
    property rect videoBounds
    property bool quitAfter: false

    function stageFailed(stage, errorCode, failingPorts)
    {
        // Surface the error after the connection attempt has finished.
        failureText = qsTr("Starting %1 failed: Error %2").arg(stage).arg(errorCode)

        if (failingPorts) {
            failureText += "\n\n" + qsTr("Check your firewall and port forwarding rules for port(s): %1").arg(failingPorts)
        }
    }

    function displayLaunchError(text)
    {
        // Surface the error after the connection attempt has finished.
        failureText = text
        console.error(text)
    }

    function quitStarting()
    {
        // Keep the session's completion handler alive until the host replies.
        reveal.stop()
        waitingForFrame = false
        quitting = true
        progressCapsule.visible = true
        window.visible = true
    }

    function sessionFinished(portTestResult)
    {
        reveal.stop()
        waitingForFrame = false
        if (session && session.reconnectRequested) return
        if (portTestResult !== 0 && portTestResult !== -1 && failureText) {
            failureText += "\n\n" + qsTr("This PC's Internet connection is blocking Moonbeam. Streaming over the Internet may not work while connected to this network.")
        }

        // Re-enable GUI gamepad usage now
        SdlGamepadKeyNavigation.enable()

        if (failureText && session) {
            leaving.stop()
            leavingVideoWindow = false
            leaveTransitionDone = false
            cover.opacity = 1
            retrySession = session.replacementSession(true)
            session = null
            progressCapsule.visible = false
            window.visible = true
            retryButton.forceActiveFocus(Qt.TabFocusReason)
            return
        }
        leaveStream()
    }

    function startLeaveTransition(overVideo) {
        if (leaving.running || leaveTransitionDone) return
        leavingArtwork = cover.artwork
        leavingVideoWindow = overVideo
        progressCapsule.visible = false
        reveal.stop()
        leaving.start()
    }

    function leaveStream(backToLibrary) {
        returnHome = !!backToLibrary
        leaveRequested = true
        if (leaveTransitionDone) finishLeave()
        else startLeaveTransition(!window.visible && videoBounds.width > 0)
    }

    function finishLeave() {
        leavingVideoWindow = false
        retrySession = null
        if (latencyMessage) {
            window.visible = true
            window.showLatencyMessage(latencyMessage, quitAfter)
            if (quitAfter) return
        }
        if (quitAfter) Qt.quit()
        else {
            window.visible = true
            if (returnHome) window.returnToLibrary()
            else stackView.pop()
        }
    }

    function retryStream() {
        if (!retrySession) return
        var next = retrySession
        retrySession = null
        stackView.replace("qrc:/gui/StreamSegue.qml", {
            session: next, appName: appName, desktopCover: desktopCover, quitAfter: quitAfter,
            isResume: isResume, reconnecting: reconnecting || completedSteps === 15
        })
    }

    Connections {
        target: session
        function onVideoWindowReady(bounds, waiting) {
            videoBounds = bounds
            waitingForFrame = waiting
            progressCapsule.visible = waiting
            window.visible = false
        }
        function onPostStreamLatency(message) { latencyMessage = message }
        function onLeavingVideo(bounds) {
            videoBounds = bounds
            startLeaveTransition(true)
        }
        function onVideoGeometryChanged(bounds) { videoBounds = bounds }
        function onFirstFramePresented() {
            if (waitingForFrame && !reconnecting) {
                session.setCoverRevealing(true)
                reveal.restart()
            }
            waitingForFrame = false
            completedSteps = 15
            progressCapsule.visible = false
        }
        function onConnectionStepCompleted(bit) { completedSteps |= bit }
        function onReadyForDeletion() {
            if (!session || !session.reconnectRequested) return
            var next = session.replacementSession()
            window.visible = true
            stackView.replace("qrc:/gui/StreamSegue.qml", {session: next, appName: appName, desktopCover: desktopCover, isResume: true, reconnecting: true, quitAfter: quitAfter})
        }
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

        // Hook up our signals
        session.stageFailed.connect(stageFailed)
        session.displayLaunchError.connect(displayLaunchError)
        session.quitStarting.connect(quitStarting)
        session.sessionFinished.connect(sessionFinished)

        // Ensure the SystemProperties async thread is finished,
        // since it may currently be using the SDL video subsystem
        SystemProperties.waitForAsyncLoad()

        // Kick off the stream
        streamLoader.active = true
    }

    Timer {
        id: startSessionTimer
        onTriggered: {
            // Garbage collect QML stuff before we start streaming,
            // since we'll probably be streaming for a while and we
            // won't be able to GC during the stream.
            gc()

            // Run the streaming session to completion
            session.start()
        }
    }

    Loader {
        id: streamLoader
        active: false
        asynchronous: true

        onLoaded: {
            // Stop GUI gamepad usage now
            SdlGamepadKeyNavigation.disable()

            // Initialize the session and probe for host/client capabilities
            if (!session.initialize(window)) {
                if (!failureText) failureText = qsTr("Unable to start the stream.")
                sessionFinished(0)
                return;
            }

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

    Item {
        id: cover
        z: -1
        parent: frameWaitWindow.visible ? frameWaitWindow.contentItem : segue
        anchors.fill: parent
        visible: leaving.running || leavingVideoWindow || (!reconnecting && (waitingForFrame || reveal.running || window.visible))
        readonly property var artwork: desktopCover ? ({}) : session ? session.cachedCover :
                                       retrySession ? retrySession.cachedCover : ({})
        readonly property var displayedArtwork: leaving.running || leavingVideoWindow ? leavingArtwork : artwork
        PearlBackground {
            anchors.fill: parent
            pearlLight: desktopCover
            colors: cover.displayedArtwork.colors || ["#fbfcff", "#95bbe3", "#b4abdf", "#9bd7d0"]
        }
        Rectangle {
            id: poster
            visible: !desktopCover
            height: Math.min(parent.height * 0.54, parent.width * 0.9, 420)
            width: height * 2 / 3
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height * 0.42 - height / 2
            radius: 20
            color: "#1a1d25"
            Canvas {
                id: art
                anchors.fill: parent
                property url source: cover.displayedArtwork.url || ""
                onSourceChanged: if (source.toString()) loadImage(source.toString()); else requestPaint()
                onImageLoaded: requestPaint()
                onPaint: {
                    var ctx = getContext("2d")
                    if (!ctx || width <= 0 || height <= 0) return
                    ctx.clearRect(0, 0, width, height)
                    ctx.save()
                    ctx.beginPath()
                    ctx.roundedRect(0, 0, width, height, 20, 20)
                    ctx.clip()
                    if (source.toString() && isImageLoaded(source.toString())) {
                        var size = cover.displayedArtwork.size
                        var scale = Math.max(width / size.width, height / size.height)
                        var sw = width / scale, sh = height / scale
                        ctx.drawImage(source.toString(), (size.width-sw)/2, (size.height-sh)/2,
                                      sw, sh, 0, 0, width, height)
                    } else {
                        var fallback = ctx.createLinearGradient(0, 0, 0, height)
                        fallback.addColorStop(0, "#21242c")
                        fallback.addColorStop(1, "#2e323e")
                        ctx.fillStyle = fallback
                        ctx.fillRect(0, 0, width, height)
                    }
                    var shade = ctx.createLinearGradient(0, height * 0.605, 0, height)
                    shade.addColorStop(0, "transparent")
                    shade.addColorStop(1, "rgba(0,0,0,0.62)")
                    ctx.fillStyle = shade
                    ctx.fillRect(0, 0, width, height)
                    ctx.restore()
                }
            }
            Label {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 16 }
                text: appName
                color: "white"
                font.bold: true
                font.pixelSize: 25
                wrapMode: Text.Wrap
                elide: Text.ElideRight
                maximumLineCount: 3
            }
        }
    }
    SequentialAnimation {
        id: leaving
        NumberAnimation {
            target: cover; property: "opacity"; from: 0; to: 1
            duration: SystemProperties.prefersReducedMotion() ? 100 : 500
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.16, 1, 0.3, 1, 1, 1]
        }
        PauseAnimation { duration: SystemProperties.prefersReducedMotion() ? 0 : 100 }
        onFinished: {
            leaveTransitionDone = true
            if (leaveRequested) finishLeave()
        }
    }
    NumberAnimation {
        id: reveal
        target: cover
        property: "opacity"
        from: 1; to: 0
        duration: SystemProperties.prefersReducedMotion() ? 120 : 700
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.16, 1, 0.3, 1, 1, 1]
        onStopped: {
            cover.opacity = 1
            if (session) session.setCoverRevealing(false)
        }
    }

    ClearGlass {
        id: failurePanel
        visible: !!retrySession && !leaving.running
        anchors.centerIn: parent
        width: Math.min(460, Math.max(1, parent.width - 28))
        height: Math.min(Math.max(1, parent.height - 16), errorTitle.implicitHeight + detailLabel.implicitHeight + helpLink.height + actions.height + 44)
        radius: 30
        color: "#eff1f5f8"
        Label {
            id: errorTitle
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14 }
            text: qsTr("Stream connection failed")
            font.bold: true
            font.pixelSize: 20
            color: "#192c40"
            wrapMode: Text.Wrap
        }
        Flickable {
            id: details
            anchors { top: errorTitle.bottom; bottom: helpLink.top; left: errorTitle.left; right: errorTitle.right; topMargin: 6; bottomMargin: 8 }
            clip: true
            contentWidth: width
            contentHeight: detailLabel.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Label {
                id: detailLabel
                width: parent.width
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: segue.failureText
                color: "#192c40"
            }
        }
        Button {
            id: helpLink
            anchors { left: errorTitle.left; bottom: actions.top }
            visible: SystemProperties.hasBrowser
            height: visible ? implicitHeight : 0
            flat: true
            text: qsTr("Troubleshooting")
            onClicked: Qt.openUrlExternally("https://github.com/moonlight-stream/moonlight-docs/wiki/Troubleshooting")
        }
        Row {
            id: actions
            anchors { bottom: parent.bottom; left: errorTitle.left; right: errorTitle.right; bottomMargin: 14 }
            spacing: 8
            Button {
                id: retryButton
                width: (parent.width - parent.spacing) / 2
                text: qsTr("Try again")
                onClicked: retryStream()
                KeyNavigation.right: returnButton
            }
            Button {
                id: returnButton
                width: retryButton.width
                text: quitAfter ? qsTr("Exit") : qsTr("Back to library")
                onClicked: leaveStream(true)
                KeyNavigation.left: retryButton
            }
        }
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) leaveStream(true)
            else if (event.key === Qt.Key_Down || event.key === Qt.Key_Up)
                details.contentY = Math.max(0, Math.min(details.contentHeight - details.height,
                    details.contentY + (event.key === Qt.Key_Down ? 40 : -40)))
            else return
            event.accepted = true
        }
    }

    Window {
        id: frameWaitWindow
        transientParent: null
        flags: Qt.ToolTip | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
        color: "transparent"
        visible: segue.waitingForFrame || reveal.running || segue.leavingVideoWindow
        width: Math.max(1, segue.videoBounds.width)
        height: Math.max(1, segue.videoBounds.height)
        x: segue.videoBounds.x
        y: segue.videoBounds.y
    }
    ClearGlass {
        id: progressCapsule
        parent: segue.waitingForFrame ? frameWaitWindow.contentItem : segue
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 32
        width: Math.max(1, Math.min(parent.width - 32, stages.implicitWidth + 48))
        height: stages.implicitHeight + 20
        radius: 28
        color: "#d6edf5fc"
        Column {
            id: stages
            anchors.centerIn: parent
            spacing: 2
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: quitting ? qsTranslate("QuitSegue", "Quitting %1...").arg(appName) :
                      reconnecting ? qsTr("Reconnecting to %1").arg(appName) : qsTr("Connecting to %1").arg(appName)
                color: "#192c40"; font.pixelSize: 16; font.bold: true
            }
            Row {
                visible: !quitting
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 12
                Repeater {
                    model: [qsTr("Handshake"), qsTr("Video"), qsTr("Audio"), qsTr("Input")]
                    Label {
                        readonly property bool done: (completedSteps & (1 << index)) !== 0
                        text: (done ? "✓ " : "") + modelData
                        color: done ? "#16735b" : "#53687b"; font.pixelSize: 13
                    }
                }
            }
        }
    }
}
