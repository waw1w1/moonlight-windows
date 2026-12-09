import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.12
import QtQuick.Controls.Material 2.2
import QtQuick.Window 2.12
import SystemProperties 1.0
import "DisplayModes.js" as DisplayModes

Rectangle {
    id: island
    property int selectedWidth: 1280
    property int selectedHeight: 720
    property int selectedFps: 60
    property bool systemKeysActive: false
    property bool expanded: false
    property var screenConfig: ({})
    property int page: 0
    property string errorText: ""
    property bool saving: false
    property bool confirming: false
    property var configured: stream.videoSettings()
    property var readings: ({})
    property int elapsed: stream.elapsedStreamSeconds()
    readonly property string sessionDuration: (elapsed < 600 ? "0" : "") + Math.floor(elapsed / 60) + ":" + ("0" + elapsed % 60).slice(-2)
    property bool dimmed: false
    property rect streamBounds
    property bool pinned: stream.isPinned()
    property bool miniWindow: false
    property bool videoEditor: false
    property var input: stream.inputOptions()
    property var history: []
    property var draft: ({})
    property bool draftLoaded: false
    readonly property var picturePreview: draftLoaded ? {
        "width": selectedWidth, "height": selectedHeight, "fps": draft.fixedFps ? configured.fps : selectedFps,
        "bitrate": vb.value, "codec": DisplayModes.codecValues[vc.currentIndex]
    } : configured
    readonly property bool hasReadings: [readings.host, readings.rtt, readings.decode, readings.received].some(
        function(value) { return typeof value === "number" && isFinite(value) && value >= 0 })
    readonly property color severityColor: warning === qsTr("Network") ? "#ffaaa2" :
                                           warning ? "#ffc27d" : hasReadings ? "#78d2b0" : "#d4e4f3"
    readonly property string orbWarning: stream.islandWarningsEnabled ? warning : ""
    readonly property string warning: stream.connectionPoor || readings.loss > 1 || readings.jitter > 10 ? qsTr("Network") :
                                      readings.decode > 10 || (readings.rendered >= 0 && readings.received - readings.rendered > 10) ? qsTr("Decode") :
                                      readings.host > 12 || (readings.received >= 0 && readings.received < stream.targetFps * .85) ? qsTr("Host") : ""
    readonly property real availableWidth: streamBounds.width || Screen.width
    readonly property real availableHeight: streamBounds.height || Screen.height
    readonly property real margin: Math.min(24, Math.min(availableWidth, availableHeight) / 8)
    readonly property real panelWidth: Math.max(56, Math.min(392, availableWidth - 2 * margin))
    readonly property real panelHeight: Math.max(56, Math.min(availableHeight - 2 * margin, controls.implicitHeight + islandHeader.implicitHeight + 26))
    property real opening: expanded ? 1 : 0
    SpringPosition { id: warningSize; target: orbWarning ? 1 : 0; stiffness: 240; dampingRatio: 0.77 }
    SpringPosition { id: contentSize; target: panelHeight; stiffness: 260; dampingRatio: 0.84 }
    readonly property real closedWidth: 56 + 96 * Math.max(0, Math.min(1, warningSize.value))
    width: closedWidth + (panelWidth - closedWidth) * opening
    height: 56 + (Math.max(56, contentSize.value) - 56) * opening
    radius: 28 + 10 * opening
    color: Qt.rgba(16 / 255, 24 / 255, 37 / 255, .13 + .09 * opening)
    border.color: "#99e3f1fa"
    SpringPosition { id: appearance; stiffness: 260; dampingRatio: 0.62 }
    Component.onCompleted: appearance.target = 1
    readonly property real panelFade: Math.max(0, Math.min(1, (opening - .4) / .45))
    readonly property real panelShift: SystemProperties.prefersReducedMotion() ? 0 : 6 * (1 - panelFade)
    property real idleOpacity: dimmed ? 0.42 : 1
    opacity: idleOpacity * Math.max(0, Math.min(1, appearance.value))
    scale: SystemProperties.prefersReducedMotion() ? 1 : Math.max(.001, appearance.value)
    Material.theme: Material.Dark
    Material.accent: "#84d2e6"
    Behavior on opening {
        enabled: !SystemProperties.prefersReducedMotion()
        NumberAnimation { duration: 420; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.26, 0.08, 0.24, 1, 1, 1] }
    }
    Behavior on idleOpacity {
        NumberAnimation {
            duration: SystemProperties.prefersReducedMotion() ? 120 : 250
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.16, 1, 0.3, 1, 1, 1]
        }
    }

    function toggle() { expanded = !expanded }
    function pictureChanges(includeHidden) {
        var changes = {}
        if (!draftLoaded) return changes
        var values = {width: selectedWidth, height: selectedHeight, bitrate: vb.value,
            codec: DisplayModes.codecValues[vc.currentIndex], audio: audioMode.currentIndex,
            hdr: hdrBox.checked, pacing: pacingBox.currentIndex, muteExit: muteExit.checked,
            hostAudio: hostAudio.checked, optimize: optimize.checked}
        if (!draft.fixedFps || includeHidden) {
            values.fps = selectedFps
            values.unlockFps = unlockFps.checked
        }
        for (var key in values) {
            if (values[key] !== draft[key]) changes[key] = values[key]
        }
        return changes
    }
    function loadPictureDraft(changes) {
        configured = stream.videoSettings()
        draft = Object.assign({}, configured, {fps: configured.globalFps || configured.fps,
                                               unlockFps: !!configured.unlockFps})
        var values = Object.assign({}, draft, changes)
        selectedWidth = values.width
        selectedHeight = values.height
        resolution.currentIndex = resolution.indexFor(selectedWidth, selectedHeight)
        unlockFps.checked = !!values.unlockFps
        selectedFps = values.fps
        vb.value = values.bitrate
        vc.currentIndex = DisplayModes.codecValues.indexOf(values.codec)
        audioMode.currentIndex = values.audio
        hdrBox.checked = values.hdr
        pacingBox.currentIndex = values.pacing
        muteExit.checked = values.muteExit
        hostAudio.checked = values.hostAudio
        optimize.checked = values.optimize
        draftLoaded = true
        fpsChoice.syncIndex()
    }
    function showReconnected(changes) {
        if (changes && Object.keys(changes).length) loadPictureDraft(changes)
        expanded = true
        showNotice(qsTr("Connected with the new settings"))
    }
    function showNotice(text) {
        var window = island.Window.window
        var restoreFocus = expanded && window && window.active
        noticeLabel.text = text
        reconnectNoticeTimer.restart()
        if (restoreFocus && !window.active) window.requestActivate()
    }
    function closePanel() { expanded = false }
    function back() { if (videoEditor) editPicture(false); else expanded = false }
    function focusTab() {
        var tab = tabRepeater.itemAt(page)
        if (expanded && tab) tab.forceActiveFocus(Qt.TabFocusReason)
    }
    function selectTab(index) {
        page = Math.max(0, Math.min(3, index))
        focusTab()
    }
    function editPicture(open) {
        if (!expanded || page !== 1) return
        videoEditor = open
        if (open) loadScreenConfig()
        var target = open ? editorBack : adjustPicture
        target.forceActiveFocus(Qt.TabFocusReason)
        pageScroll.resetPage()
    }
    function navigate(key) {
        if (key === "back") { back(); return }
        if (key === "previous" || key === "next") {
            selectTab(page + (key === "next" ? 1 : -1))
            return
        }
        var current = island.Window.activeFocusItem
        if (key === "left" || key === "right") {
            var delta = key === "right" ? 1 : -1
            if (current && typeof current.adjust === "function") {
                current.adjust(delta)
            } else if (current && typeof current.valueAt === "function" && current.moved) {
                current.value = Math.max(current.from, Math.min(current.to, current.value + delta * (current.stepSize || 1)))
                current.moved()
            } else if (current && current.activated && typeof current.currentIndex === "number") {
                current.currentIndex = Math.max(0, Math.min(current.count-1, current.currentIndex + delta))
                current.activated(current.currentIndex)
            } else if (current === tabRepeater.itemAt(page)) {
                selectTab(page + delta)
            }
            return
        }
        if (key === "activate") {
            if (current && typeof current.valueAt === "function" && typeof current.adjust === "function") {
                current.adjust(1)
                return
            }
            if (current && current.enabled && typeof current.clicked === "function") {
                if (current.checkable) current.toggle()
                current.clicked()
            }
        } else if (key === "down" && page === 1 && current === tabRepeater.itemAt(page)) {
            var firstAction = videoEditor ? editorBack : adjustPicture
            firstAction.forceActiveFocus(Qt.TabFocusReason)
        } else if (current) {
            current.nextItemInFocusChain(key !== "up").forceActiveFocus(Qt.TabFocusReason)
        }
    }
    property int stickDevice: -1
    property int stickX: 0
    property int stickY: 0
    property string stickDirection: ""
    function releaseStick(device) {
        if (device !== stickDevice) return
        stickRepeat.stop()
        stickDirection = ""
        stickX = stickY = 0
        stickDevice = -1
    }
    function moveStick(device, horizontal, value) {
        if (!expanded) return
        if (device !== stickDevice) {
            if (Math.abs(value) < 32768 * 0.55) return
            releaseStick(stickDevice)
            stickDevice = device
        }
        if (horizontal) stickX = value
        else stickY = value
        var x = Math.abs(stickX), y = Math.abs(stickY)
        var direction = Math.max(x, y) < 32768 * 0.55 ? "" :
            x > y ? (stickX < 0 ? "left" : "right") : (stickY < 0 ? "up" : "down")
        if (direction === stickDirection) return
        stickRepeat.stop()
        stickDirection = direction
        if (!direction) return
        navigate(direction)
        stickRepeat.interval = 340
        stickRepeat.start()
    }
    Timer {
        id: stickRepeat
        onTriggered: {
            if (!expanded || !stickDirection) return
            navigate(stickDirection)
            interval = 130
            restart()
        }
    }
    function display(value, suffix, whole) {
        if (typeof value !== "number" || !isFinite(value) || value < 0) return "—"
        return Number(whole ? Math.round(value) : value).toLocaleString(Qt.locale(), "f", whole ? 0 : 1) + suffix
    }
    readonly property int subpageOrder: page * 2 + (videoEditor ? 1 : 0)
    PageTransition { id: pageMotion; pageWidth: pageScroll.width }
    onSubpageOrderChanged: Qt.callLater(animateSubpage)
    function animateSubpage() { pageMotion.enter(subpageOrder) }
    onVideoEditorChanged: pageScroll.resetPage()
    function loadScreenConfig() {
        if (!stream.hasSuperScreen) return
        screenConfig = stream.displayConfig()
        superScreenAction.checked = !!screenConfig.enabled
        mode.currentIndex = ["host", "client", "custom"].indexOf(screenConfig.mode)
        w.text = String(screenConfig.width)
        h.text = String(screenConfig.height)
        hz.text = String(screenConfig.hz)
    }
    function submitDisplay(enable) {
        if (saving) return
        errorText = ""
        var nextMode = screenConfig.mode
        var width = screenConfig.width, height = screenConfig.height, rate = screenConfig.hz
        if (enable === screenConfig.enabled) {
            nextMode = modes[mode.currentIndex]
            if (nextMode === "custom") {
                width = Number(w.text)
                height = Number(h.text)
                if (!(width >= 1 && width <= 16384 && height >= 1 && height <= 16384)) {
                    errorText = qsTr("Enter a whole number between 1 and %1").arg(16384)
                    return
                }
            }
            rate = Number(hz.text)
            if (!(rate >= 1 && rate <= 1000)) {
                errorText = qsTr("Enter a whole number between 1 and %1").arg(1000)
                return
            }
        }
        saving = true
        Qt.inputMethod.hide()
        superScreenAction.forceActiveFocus(Qt.TabFocusReason)
        stream.applyDisplay(enable, nextMode, width, height, rate)
    }
    readonly property var modes: ["host", "client", "custom"]
    onPageChanged: { pageScroll.resetPage(); videoEditor = false; confirming = false; errorText = "" }
    onExpandedChanged: {
        releaseStick(stickDevice)
        confirming = false; confirmTimer.stop()
        stream.setIslandExpanded(expanded)
        if (expanded) { dimmed = false; systemKeysActive = stream.systemKeysBeforeIsland() }
        videoEditor = false
        if (expanded) { pageScroll.resetPage(); focusTab() }
    }
    Timer {
        id: idle
        interval: 3500
        running: !expanded && !orbWarning && !orbPointer.pressed
        onRunningChanged: if (running) dimmed = false
        onTriggered: dimmed = true
    }
    onOrbWarningChanged: if (orbWarning) dimmed = false
    Timer { id: readingsTimer; interval: 1000; running: true; repeat: true; onTriggered: {
        elapsed = stream.elapsedStreamSeconds()
        readings = stream.streamReadings()
        history = history.slice(-59).concat([readings.rendered > 0 ? 1000 / readings.rendered : -1])
        if (expanded && page === 0) chart.requestPaint()
    } }
    Timer { id: confirmTimer; interval: 4000; onTriggered: confirming = false }
    Connections {
        target: stream
        function onScreenApplied(message) {
            saving = false; errorText = ""
            superScreenAction.checked = !!screenConfig.enabled
            if (!message) {
                loadScreenConfig()
                if (draftLoaded) loadPictureDraft(pictureChanges(true))
                else configured = stream.videoSettings()
                showNotice(configured.refreshChanged ?
                    qsTr("Desktop updated. Reconnect to stream at a target of %1 FPS.").arg(configured.fps) :
                    qsTr("Super Screen settings applied"))
            } else {
                showNotice(qsTr("Super Screen request failed: %1").arg(message))
            }
        }
    }
    Timer { id: reconnectNoticeTimer; interval: 2600 }
    Window {
        id: reconnectNotice
        visible: !island.miniWindow && reconnectNoticeTimer.running && island.streamBounds.width > 0
        flags: Qt.ToolTip | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
        color: "transparent"
        width: Math.min(noticeLabel.implicitWidth + 40, island.streamBounds.width)
        height: noticeLabel.implicitHeight + 24
        x: island.streamBounds.x + (island.streamBounds.width - width) / 2
        y: island.streamBounds.y + 26
        Rectangle {
            anchors.fill: parent; radius: 24; color: "#d6101825"; border.color: "#65ffffff"
            Label {
                id: noticeLabel
                width: Math.max(1, parent.width - 40)
                anchors.centerIn: parent
                color: "#f2f8ff"; font.bold: true; horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }
        }
    }
    Window {
        id: pinnedStats
        visible: !island.miniWindow && island.pinned && island.streamBounds.width > 0
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
        color: "transparent"
        x: island.streamBounds.x + 16; y: island.streamBounds.y + 16
        width: pinnedLabel.implicitWidth + 28; height: pinnedLabel.implicitHeight + 14
        Rectangle {
            anchors.fill: parent; radius: 18; color: "#17101620"; border.color: "#65ffffff"
            Label {
                id: pinnedLabel
                anchors.centerIn: parent; color: "#f2f8ff"; font.pixelSize: 14; font.bold: true
                text: qsTr("%1 FPS · %2 ms · %3% loss")
                    .arg(display(readings.rendered, "", true))
                    .arg(display(readings.rtt, "", true))
                    .arg(display(readings.loss, ""))
            }
        }
    }
    Row {
        id: orbFace
        anchors.centerIn: parent
        visible: opening < .6
        opacity: Math.max(0, 1 - opening * 3)
        spacing: 8
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 20; height: 20; radius: 10; color: "transparent"; border.width: 2
            border.color: orbWarning ? severityColor : "#f2f8ff"
        }
        Label {
            visible: !!orbWarning
            readonly property real metric: {
                var value = orbWarning === qsTr("Decode") ? readings.decode : orbWarning === qsTr("Host") ? readings.host : readings.rtt
                return typeof value === "number" ? value : -1
            }
            text: orbWarning ? orbWarning + (metric >= 0 ? " " + Math.round(metric) + " ms" : "") : ""
            color: "#f2f8ff"; font.bold: true
        }
    }
    MouseArea {
        id: orbPointer
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Open stream controls")
        Accessible.onPressAction: island.expanded = true
        anchors.fill: parent
        visible: !expanded
        property point start
        property bool moved
        onPressed: { start = Qt.point(mouse.x, mouse.y); moved = false; dimmed = false }
        onPositionChanged: if (pressed) {
            var dx = mouse.x - start.x, dy = mouse.y - start.y
            if (moved || Math.hypot(dx, dy) > 8) { moved = true; stream.moveIsland(dx, dy) }
        }
        onReleased: { if (!moved) expanded = true; else stream.saveIslandPosition() }
    }
    ColumnLayout {
        id: islandHeader
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 14; anchors.rightMargin: 14
        spacing: 14
        opacity: panelFade
        transform: Translate { y: panelShift }
        enabled: expanded
        visible: expanded || opening > .02
        Item {
            Layout.fillWidth: true; Layout.preferredHeight: 20
            Rectangle { anchors.centerIn: parent; width: 36; height: 3; radius: 1.5; color: "#61ffffff" }
            MouseArea {
                anchors.fill: parent
                property point start
                property bool dragged: false
                onPressed: { start = Qt.point(mouse.x, mouse.y); dragged = false }
                onPositionChanged: if (pressed) {
                    var dx = mouse.x-start.x, dy = mouse.y-start.y
                    if (dragged || Math.hypot(dx,dy) > 8) { dragged = true; stream.moveIsland(dx,dy) }
                }
                onReleased: if (dragged) stream.saveIslandPosition()
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            radius: 24
            color: "#1affffff"
            SpringPosition { id: tabPosition; target: page }
            ClearGlass {
                x: 4 + width * (Qt.application.layoutDirection === Qt.RightToLeft ? 3 - tabPosition.value : tabPosition.value)
                y: 4; width: (parent.width - 8) / 4; height: 40; radius: 20
                color: "#2882bceb"
            }
            RowLayout {
                anchors.fill: parent; anchors.margins: 4; spacing: 0
                layoutDirection: Qt.application.layoutDirection
                Repeater {
                    id: tabRepeater
                    model: [qsTr("Status"), qsTr("Picture"), qsTr("Controls"), qsTr("End")]
                    Button {
                        Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.fillHeight: true
                        text: modelData; leftPadding: 2; rightPadding: 2; font.pixelSize: 15
                        Accessible.role: Accessible.PageTab
                        Accessible.selected: page === index
                        background: Rectangle { radius: 20; color: "transparent"; border.color: parent.visualFocus ? "white" : "transparent" }
                        activeFocusOnTab: page === index || activeFocus
                        onClicked: selectTab(index)
                    }
                }
            }
        }
    }
    Flickable {
        id: pageScroll
        anchors.top: islandHeader.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 14; anchors.topMargin: 12
        opacity: panelFade
        transform: Translate { y: panelShift }
        enabled: expanded
        visible: expanded || opening > .02
        clip: true
        contentWidth: width
        contentHeight: controls.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        function reveal(item) {
            if (!item || !expanded) return
            var node = item
            while (node && node !== controls) node = node.parent
            if (!node) return
            var y = item.mapToItem(controls, 0, 0).y
            if (y < contentY) contentY = y
            else if (y + item.height > contentY + height) contentY = Math.max(0, Math.min(contentHeight-height, y + item.height-height))
        }
        Connections {
            target: island.Window.window
            function onActiveFocusItemChanged() { pageScroll.reveal(island.Window.activeFocusItem) }
        }
        function resetPage() { contentY = 0 }

    PageLayers {
        page: controls
        motion: pageMotion
        scrollOffset: pageScroll.contentY
        height: pageScroll.height
        z: 1
    }
    ColumnLayout {
        id: controls
        width: pageScroll.width
        spacing: 6
        IslandAction { id: editorBack; trailingSymbol: "‹"; visible: videoEditor; Layout.fillWidth: true; text: qsTr("Back"); onClicked: back() }
        RowLayout {
            visible: page === 0
            Rectangle { width: 12; height: 12; radius: 6; color: severityColor }
            ColumnLayout {
                Layout.fillWidth: true; spacing: 0
                Label {
                    Layout.fillWidth: true; wrapMode: Text.Wrap
                    text: warning === qsTr("Network") ? qsTr("Network is slowing the stream") :
                          warning === qsTr("Decode") ? qsTr("Decoder is falling behind") :
                          warning ? qsTr("Host is sending frames slowly") : hasReadings ? qsTr("Smooth") : qsTr("Waiting for readings")
                    font.bold: true; font.pixelSize: 18
                }
                Label {
                    Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: 13
                    text: warning === qsTr("Network") ? qsTr("Round trip %1 ms · Jitter %2 ms · Loss %3%").arg(display(readings.rtt,"", true)).arg(display(readings.jitter,"", true)).arg(display(readings.loss,"")) :
                          warning === qsTr("Decode") ? qsTr("Decode time %1 ms · Rendered %2 FPS").arg(display(readings.decode,"")).arg(display(readings.rendered,"", true)) :
                          warning ? qsTr("Host processing %1 ms · Received %2 FPS").arg(display(readings.host,"")).arg(display(readings.received,"", true)) :
                          readings.received >= 0 ? qsTr("No bottleneck detected in the available readings.") : qsTr("Measurements appear as the stream runs.")
                }
            }
        }
        RowLayout {
            visible: page === 0; Layout.fillWidth: true
            Layout.leftMargin: 4; Layout.rightMargin: 4; spacing: 0
            Repeater {
                model: [[qsTr("Host"), readings.host], [qsTr("Network"), readings.rtt], [qsTr("Decode"), readings.decode]]
                RowLayout {
                    Layout.fillWidth: true; Layout.preferredWidth: index === 2 ? 90 : 104; spacing: 0
                    Rectangle {
                        readonly property bool highlighted: warning === modelData[0]
                        Layout.fillWidth: true; Layout.preferredHeight: 64
                        color: highlighted ? Qt.rgba(severityColor.r, severityColor.g, severityColor.b, 0.2) : "#0bffffff"
                        border.width: highlighted ? 1.5 : 0; border.color: severityColor; radius: 16
                        Column {
                            x: 12; y: 10
                            Label { text: modelData[0]; font.pixelSize: 13; color: "#d4e4f3" }
                            Row {
                                spacing: 3
                                Label { text: display(modelData[1], "", index === 1); font.pixelSize: 22; color: "#f2f8ff" }
                                Label { anchors.bottom: parent.bottom; anchors.bottomMargin: 3; text: qsTr("ms"); font.pixelSize: 12; color: "#d4e4f3" }
                            }
                        }
                    }
                    Label {
                        visible: index !== 2; Layout.preferredWidth: 14
                        horizontalAlignment: Text.AlignHCenter; text: "›"; color: "#d4e4f3"
                    }
                }
            }
        }
        RowLayout {
            visible: page === 0; Layout.fillWidth: true
            Label { Layout.fillWidth: true; text: qsTr("Frame interval · Last 60 seconds"); font.pixelSize: 12 }
            Label { text: display(history.length ? history[history.length-1] : -1," ms"); font.pixelSize: 12 }
        }
        Canvas {
            id: chart
            visible: page === 0
            Layout.fillWidth: true; Layout.preferredHeight: 72; Layout.leftMargin: 8; Layout.rightMargin: 8
            Accessible.name: qsTr("Frame interval history")
            onPaint: {
                var ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                var budget = stream.targetFps > 0 ? 1000 / stream.targetFps : 0
                var upper = Math.max(budget * 3, Math.max.apply(null, history))
                if (!(upper > 0)) return
                function y(ms) { return height - 4 - Math.min(1, ms / upper) * (height - 8) }
                if (budget) {
                    ctx.beginPath()
                    for (var dash = 0; dash < width; dash += 7) {
                        ctx.moveTo(dash, y(budget)); ctx.lineTo(Math.min(dash + 3, width), y(budget))
                    }
                    ctx.lineWidth = 1; ctx.strokeStyle = "#59d4e4f3"; ctx.stroke()
                }
                var color = warning ? String(severityColor) : "#f2f8ff"
                ctx.lineWidth = 2; ctx.strokeStyle = color; ctx.fillStyle = color
                ctx.lineCap = "round"; ctx.lineJoin = "round"
                ctx.beginPath()
                var started = false
                for (var i = 0; i < history.length; i++) {
                    var sample = history[i]
                    if (!(sample > 0) || !isFinite(sample)) { started = false; continue }
                    var x = (60 - history.length + i) * width / 59
                    if (!started) {
                        ctx.moveTo(x, y(sample))
                        ctx.fillRect(x - 1, y(sample) - 1, 2, 2)
                    } else ctx.lineTo(x, y(sample))
                    started = true
                }
                ctx.stroke()
            }
        }
        GridLayout {
            visible: page === 0; columns: 2; Layout.fillWidth: true
            Repeater {
                model: [qsTr("Frame rate"), qsTr("Received %1 · Rendered %2").arg(display(readings.received,"", true)).arg(display(readings.rendered,"", true)),
                        qsTr("Frame loss"), display(readings.loss, "%"),
                        qsTr("Picture"), stream.videoMode.split(" · ")[0] + (readings.decoder ? " · " + readings.decoder : ""),
                        qsTr("Bitrate (configured)"), display(configured.bitrate / 1000, " Mbps")]
                Label { text: modelData; Layout.fillWidth: true; wrapMode: Text.Wrap; horizontalAlignment: index % 2 ? Text.AlignRight : Text.AlignLeft }
            }
        }
        GlassSwitch { onVideo: true; visible: page === 0; Layout.fillWidth: true; text: qsTr("Pin readings to a screen corner"); checked: pinned; onClicked: { pinned = checked; stream.setPinned(checked) } }
        GridLayout {
            id: pictureOverview
            Layout.leftMargin: 8; Layout.rightMargin: 8; rowSpacing: 5
            visible: page === 1 && !videoEditor
            Layout.fillWidth: true; columns: 2
            Repeater {
                model: [qsTr("Video resolution"), resolution.labelFor(picturePreview.width, picturePreview.height),
                        qsTr("Video frame rate"), configured.fixedFps ? stream.targetFps + " FPS" : fpsChoice.labelFor(picturePreview.fps),
                        qsTr("Video bitrate"), display(picturePreview.bitrate / 1000, " Mbps"),
                        qsTr("Change codec settings"), vc.model[DisplayModes.codecValues.indexOf(picturePreview.codec)] || "—"]
                Label { text: modelData; Layout.fillWidth: true; horizontalAlignment: index % 2 ? Text.AlignRight : Text.AlignLeft }
            }
        }
        Label { visible: page === 1 && videoEditor; text: qsTr("Takes effect immediately"); font.bold: true }
        GlassSwitch { onVideo: true; Layout.fillWidth: true; visible: page === 1 && videoEditor; text: qsTranslate("SettingsView", "Stretch video to full-screen"); checked: stream.stretchVideo(); onClicked: stream.setStretchVideo(checked) }
        GlassSwitch {
            id: superScreenAction
            visible: page === 1 && videoEditor && stream.hasSuperScreen
            Layout.fillWidth: true
            onVideo: true
            text: qsTr("Super Screen")
            description: saving ? qsTr("Updating the host desktop…") :
                                  qsTr("Desktop changes apply immediately. Stream frame rate changes on reconnect.")
            Accessible.description: description
            enabled: !saving
            onClicked: submitDisplay(!screenConfig.enabled)
        }
        ColumnLayout {
            visible: superScreenAction.visible && !!screenConfig.enabled && !saving
            Layout.fillWidth: true
            Button {
                id: mode
                property int currentIndex: 0
                readonly property var labels: [qsTr("Match host"), qsTr("Match client"), qsTr("Custom")]
                Layout.fillWidth: true
                implicitHeight: 52
                Accessible.name: qsTr("Desktop size")
                Accessible.description: labels[currentIndex] || ""
                function select(index) {
                    forceActiveFocus(Qt.TabFocusReason)
                    currentIndex = index
                    errorText = ""
                    if (index < 2 && modes[index] !== screenConfig.mode && hz.text === String(screenConfig.hz))
                        submitDisplay(true)
                }
                function adjust(delta) { select(Math.max(0, Math.min(labels.length - 1, currentIndex + delta))) }
                Keys.onLeftPressed: adjust(-1)
                Keys.onRightPressed: adjust(1)
                onClicked: select((currentIndex + 1) % labels.length)
                background: Rectangle { color: "#1cffffff"; radius: 18; border.color: mode.visualFocus ? "#bfe6fa" : "#45ffffff" }
                contentItem: RowLayout {
                    Label { Layout.fillWidth: true; text: qsTr("Desktop size"); wrapMode: Text.Wrap }
                    Repeater {
                        model: mode.labels
                        Button {
                            text: modelData
                            focusPolicy: Qt.NoFocus
                            highlighted: mode.currentIndex === index
                            onClicked: mode.select(index)
                        }
                    }
                }
            }
            IslandNumber {
                id: w; visible: mode.currentIndex === 2; Layout.fillWidth: true
                title: qsTr("Width (px)"); onEdited: errorText = ""; onDone: mode.forceActiveFocus()
            }
            IslandNumber {
                id: h; visible: mode.currentIndex === 2; Layout.fillWidth: true
                title: qsTr("Height (px)"); onEdited: errorText = ""; onDone: mode.forceActiveFocus()
            }
            IslandNumber {
                id: hz; Layout.fillWidth: true
                title: qsTr("Refresh rate (Hz)"); onEdited: errorText = ""; onDone: mode.forceActiveFocus()
            }
            IslandAction {
                id: applyDesktop
                visible: modes[mode.currentIndex] !== screenConfig.mode || hz.text !== String(screenConfig.hz) ||
                         (mode.currentIndex === 2 && (w.text !== String(screenConfig.width) || h.text !== String(screenConfig.height)))
                Layout.fillWidth: true
                text: qsTr("Apply desktop settings")
                onClicked: submitDisplay(true)
            }
        }
        Label { visible: superScreenAction.visible && !!errorText; Layout.fillWidth: true; wrapMode: Text.Wrap; text: errorText }
        IslandAction {
            chevron: true
            visible: page === 1 && !videoEditor; Layout.fillWidth: true
            id: adjustPicture
            text: qsTr("Adjust picture settings")
            onClicked: {
                if (!draftLoaded) loadPictureDraft({})
                editPicture(true)
            }
        }
        ColumnLayout {
            visible: page === 1 && videoEditor
            Layout.fillWidth: true
            spacing: 6
            Label { text: qsTr("Takes effect after reconnecting"); font.bold: true }
            IslandChoice {
                id: resolution
                Layout.fillWidth: true
                title: qsTr("Video resolution")
                readonly property var displaySettings: draftLoaded || draft.width ? draft : configured
                readonly property var presets: {
                    var limit = DisplayModes.resolutionLimit(displaySettings.displaySizes || [], SystemProperties.maximumResolution.width)
                    return [[640,360], [854,480], [1280,720], [1920,1080], [2560,1440], [3840,2160]].filter(function(size) {
                        return DisplayModes.supportsPreset(size[0], limit, size[0] === displaySettings.width && size[1] === displaySettings.height)
                    })
                }
                readonly property var detectedSizes: {
                    var choices = presets.slice()
                    var displays = displaySettings.displaySizes || []
                    for (var i = 0; i < displays.length; ++i) {
                        var modes = DisplayModes.nativeOrientations(displays[i].width, displays[i].height)
                        for (var j = 0; j < modes.length; ++j) {
                            var w = modes[j][0], h = modes[j][1]
                            if (!choices.some(function(size) { return size[0] === w && size[1] === h })) choices.push(modes[j])
                        }
                    }
                    return choices
                }
                readonly property var sizes: {
                    var w = displaySettings.width, h = displaySettings.height
                    return w && h && !detectedSizes.some(function(s) { return s[0] === w && s[1] === h }) ?
                                detectedSizes.concat([[w, h]]) : detectedSizes
                }
                model: sizes.map(function(size, i) {
                    if (i < presets.length) return size[0] === 3840 ? "4K" : size[1] + "p"
                    var dimensions = size[0] + "x" + size[1]
                    return i < detectedSizes.length ? qsTr("Native (%1)").arg(dimensions) : dimensions
                })
                function labelFor(width, height) {
                    var index = indexFor(width, height)
                    return index < sizes.length ? model[index] : width + "x" + height
                }
                function indexFor(width, height) {
                    for (var i = 0; i < sizes.length; ++i) {
                        if (sizes[i][0] === width && sizes[i][1] === height) return i
                    }
                    return sizes.length
                }
                onSelected: function(index) {
                    if (index < sizes.length) {
                        selectedWidth = sizes[index][0]
                        selectedHeight = sizes[index][1]
                    }
                }
            }
            GlassSwitch {
                id: unlockFps
                Layout.fillWidth: true
                onVideo: true
                visible: !draft.fixedFps
                text: qsTr("Unlock all possible frame rates")
                onClicked: {
                    if (!checked) selectedFps = DisplayModes.afterLock(fpsChoice.supportedRates, selectedFps)
                    fpsChoice.syncIndex()
                }
            }
            IslandChoice {
                id: fpsChoice
                Layout.fillWidth: true
                visible: !draft.fixedFps
                title: qsTr("Video frame rate")
                readonly property var supportedRates: DisplayModes.frameRates([Number(resolution.displaySettings.displayHz) || 0], draftLoaded ? unlockFps.checked : !!resolution.displaySettings.unlockFps)
                readonly property var rates: {
                    var saved = resolution.displaySettings.fps
                    var locking = draftLoaded && draft.unlockFps && !unlockFps.checked
                    return !locking && saved > 0 && supportedRates.indexOf(saved) < 0 ? supportedRates.concat([saved]) : supportedRates
                }
                model: rates.map(function(rate) {
                    if (supportedRates.indexOf(rate) < 0) return String(rate)
                    return [30,60,90,120].indexOf(rate) < 0 ? qsTr("Native (%1 FPS)").arg(rate) : rate + " FPS"
                })
                function labelFor(fps) {
                    var index = rates.indexOf(fps)
                    return index >= 0 ? model[index] : fps + " FPS"
                }
                function syncIndex() {
                    var i = rates.indexOf(selectedFps)
                    currentIndex = i < 0 ? rates.length : i
                }
                onSelected: function(index) {
                    if (index < rates.length) selectedFps = rates[index]
                }
            }
            Label {
                visible: !!draft.fixedFps
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("Super Screen sets the frame rate to %1 FPS.").arg(configured.fps)
            }
            IslandRange {
                id: vb
                Layout.fillWidth: true
                title: qsTr("Video bitrate")
                readout: display(value / 1000, " Mbps")
                from: 500
                to: Math.max(150000, draft.bitrate || 0)
                stepSize: 500
                keyStep: 1000
            }
            IslandChoice { id: pacingBox; Layout.fillWidth: true; title: qsTranslate("SettingsView", "Video frame pacing"); model: DisplayModes.pacingLabels() }
            IslandChoice { id: vc; Layout.fillWidth: true; title: qsTranslate("SettingsView", "Change codec settings"); model: DisplayModes.codecLabels() }
            GlassSwitch { id: hdrBox; onVideo: true; available: SystemProperties.supportsHdr; text: qsTranslate("SettingsView", "Enable HDR (Experimental)"); Layout.fillWidth: true }
            IslandChoice { id: audioMode; Layout.fillWidth: true; title: qsTranslate("SettingsView", "Surround sound configuration"); model: [qsTranslate("SettingsView", "Stereo"), qsTranslate("SettingsView", "5.1 surround sound"), qsTranslate("SettingsView", "7.1 surround sound")] }
            GlassSwitch { id: optimize; onVideo: true; text: qsTranslate("SettingsView", "Optimize game settings"); Layout.fillWidth: true }
            GlassSwitch { id: hostAudio; onVideo: true; text: qsTranslate("SettingsView", "Play audio on PC"); Layout.fillWidth: true }
            GlassSwitch { id: muteExit; onVideo: true; text: qsTranslate("SettingsView", "Mute the PC when streaming ends"); Layout.fillWidth: true }
            Button {
                visible: configured.refreshChanged || Object.keys(pictureChanges()).length > 0
                Layout.fillWidth: true; enabled: !saving; text: qsTr("Apply and reconnect")
                onClicked: stream.reconnectVideo(selectedWidth, selectedHeight, selectedFps, vb.value, DisplayModes.codecValues[vc.currentIndex], {unlockFps: unlockFps.checked, muteExit: muteExit.checked, audio: audioMode.currentIndex, hdr: hdrBox.checked, pacing: pacingBox.currentIndex, hostAudio: hostAudio.checked, optimize: optimize.checked})
            }
        }
        RowLayout {
            visible: page === 2; Layout.fillWidth: true
            Label { Layout.fillWidth: true; text: qsTr("Physical keyboard") }
            Label { text: systemKeysActive ? qsTr("System keys captured") : qsTr("Basic forwarding") }
        }
        IslandChoice { visible: page === 2; Layout.fillWidth: true
            title: qsTr("Physical keyboard")
            model: [qsTr("Keep system keys local"), qsTr("Capture in fullscreen"), qsTr("Always capture system keys")]
            currentIndex: stream.keyCaptureMode(); onSelected: stream.setKeyCaptureMode(currentIndex) }
        GlassSwitch { onVideo: true; Layout.fillWidth: true; visible: page === 2; text: qsTranslate("SettingsView", "Use keyboard volume keys for PC audio"); checked: input.volumeKeys; onClicked: stream.setVolumeKeysToHost(checked) }
        IslandAction { visible: page === 2 && stream.supportsScreenKeyboard(); text: qsTr("Open on-screen keyboard"); onClicked: stream.openScreenKeyboard() }
        Label { visible: page === 2 && stream.hasTouchscreen; text: qsTr("Touchscreen"); font.bold: true }
        Button {
            id: touchMode
            visible: page === 2 && stream.hasTouchscreen
            Layout.fillWidth: true
            implicitHeight: 52
            property bool trackpad: stream.trackpadEnabled()
            Accessible.name: qsTr("Touch mode")
            Accessible.description: trackpad ? qsTr("Trackpad") : qsTr("Direct touch")
            function selectMode(useTrackpad) {
                forceActiveFocus(Qt.TabFocusReason)
                if (trackpad === useTrackpad) return
                trackpad = useTrackpad
                stream.setTrackpad(useTrackpad)
            }
            function adjust(delta) { selectMode(delta > 0) }
            Keys.onLeftPressed: adjust(-1)
            Keys.onRightPressed: adjust(1)
            onClicked: selectMode(!trackpad)
            background: Rectangle { color: "#1cffffff"; radius: 18; border.color: touchMode.visualFocus ? "#bfe6fa" : "#45ffffff" }
            contentItem: RowLayout {
                Label { Layout.fillWidth: true; text: qsTr("Touch mode"); wrapMode: Text.Wrap }
                Repeater {
                    model: [qsTr("Direct touch"), qsTr("Trackpad")]
                    Button {
                        text: modelData
                        focusPolicy: Qt.NoFocus
                        highlighted: touchMode.trackpad === (index === 1)
                        onClicked: touchMode.selectMode(index === 1)
                    }
                }
            }
        }
        Label { visible: page === 2; text: qsTr("Mouse"); font.bold: true }
        GlassSwitch { onVideo: true; Layout.fillWidth: true; visible: page === 2; text: qsTr("Remote desktop mouse mode"); checked: input.absoluteMouse; onClicked: stream.toggleIslandMouse() }
        GlassSwitch { onVideo: true; Layout.fillWidth: true; id: sideButtons; visible: page === 2; text: qsTranslate("SettingsView", "Enable back and forward mouse buttons"); checked: input.sideButtons; onClicked: stream.setMouseControls(gamepadMouse.checked, stick.currentIndex, checked) }
        Label { visible: page === 2; text: qsTr("Gamepad"); font.bold: true }
        GlassSwitch { onVideo: true; Layout.fillWidth: true; id: faces; visible: page === 2; text: qsTranslate("SettingsView", "Flip face buttons"); checked: input.swapFaces; onClicked: stream.setInputOptions(checked, input.swapMouse, input.reverseScroll) }
        GlassSwitch { onVideo: true; Layout.fillWidth: true; id: gamepadMouse; visible: page === 2; text: qsTranslate("SettingsView", "Mouse emulation via gamepad"); checked: input.gamepadMouse; onClicked: stream.setMouseControls(checked, stick.currentIndex, sideButtons.checked) }
        IslandChoice {
            title: qsTranslate("SettingsView", "Use an analog stick to scroll")
            id: stick; visible: page === 2 && gamepadMouse.checked; Layout.fillWidth: true
            model: [qsTr("No scrolling stick"), qsTr("Scroll with left stick"), qsTr("Scroll with right stick")]
            currentIndex: input.scrollStick
            onSelected: stream.setMouseControls(gamepadMouse.checked, currentIndex, sideButtons.checked)
        }
        GlassSwitch {
            id: fallbackRumble
            onVideo: true; Layout.fillWidth: true
            visible: page === 2 && !!(SystemProperties.vibrationCapabilities & 1)
            text: qsTranslate("SettingsView", "Emulate rumble support with vibration")
            checked: !!input.vibrateFallback
            onClicked: { stream.setLocalVibration(checked, input.vibrateFallbackStrength, input.vibrateScreenGamepad); input = stream.inputOptions() }
        }
        IslandRange {
            id: emulatedRumble
            visible: page === 2 && fallbackRumble.checked && !!(SystemProperties.vibrationCapabilities & 2)
            Layout.fillWidth: true
            title: qsTranslate("SettingsView", "Adjust emulated rumble intensity")
            from: 1; to: 200
            value: input.vibrateFallbackStrength === undefined ? 100 : input.vibrateFallbackStrength
            onEdited: function(amount) { stream.setLocalVibration(fallbackRumble.checked, amount, screenRumble.checked); input = stream.inputOptions() }
        }
        Label { visible: page === 2 && stream.supportsTouchController; text: qsTr("Virtual controller"); font.bold: true }
        GlassSwitch { onVideo: true; Layout.fillWidth: true; id: pad; checked: stream.controllerEnabled(); visible: page === 2 && stream.supportsTouchController; text: qsTranslate("SettingsView", "Show on-screen controls"); onClicked: { stream.setTouchController(checked, false); checked = stream.controllerEnabled() } }
        IslandRange {
            id: padOpacity
            visible: page === 2 && stream.supportsTouchController && pad.checked; Layout.fillWidth: true
            title: qsTranslate("SettingsView", "Change opacity")
            value: stream.controllerOpacity()
            onEdited: function(amount) { stream.setControllerOpacity(amount) }
        }
        GlassSwitch {
            id: screenRumble
            onVideo: true; Layout.fillWidth: true
            visible: page === 2 && stream.supportsTouchController && pad.checked && !stream.compactController() && !!(SystemProperties.vibrationCapabilities & 1)
            text: qsTranslate("SettingsView", "Enable vibration")
            checked: !!input.vibrateScreenGamepad
            onClicked: { stream.setLocalVibration(fallbackRumble.checked, input.vibrateFallbackStrength, checked); input = stream.inputOptions() }
        }
        IslandAction { visible: page === 2 && stream.supportsTouchController && pad.checked; Layout.fillWidth: true; text: qsTr("Edit controller layout"); onClicked: stream.setTouchController(true, true) }
        Label { visible: page === 3; text: stream.sessionApp; font.bold: true; font.pixelSize: 22 }
        Label { visible: page === 3; text: stream.sessionHost.trim() ? qsTr("%1 · Streaming for %2").arg(stream.sessionHost).arg(sessionDuration) : qsTr("Streaming for %1").arg(sessionDuration) }
        IslandAction { visible: page === 3; Layout.fillWidth: true; text: qsTr("Reconnect"); onClicked: stream.reconnectCurrent(pictureChanges(true)) }
        IslandAction { visible: page === 3; Layout.fillWidth: true; text: qsTr("Disconnect and keep the game running on the host"); onClicked: stream.endFromIsland(false) }
        IslandAction { visible: page === 3; Layout.fillWidth: true; danger: true; text: confirming ? qsTr("Press again to quit. Unsaved progress will be lost.") : qsTr("Quit game"); onClicked: {
            if (confirming) { confirming = false; confirmTimer.stop(); stream.endFromIsland(true) }
            else { confirming = true; confirmTimer.restart() }
        } }
        IslandAction { visible: page === 3; Layout.fillWidth: true; text: miniWindow ? qsTr("Restore window") : qsTr("Picture in picture"); onClicked: stream.toggleMiniWindow() }
    }
    }
    Shortcut { sequence: stream.islandShortcut; enabled: expanded; onActivated: back() }
    Shortcut { sequence: "PgUp"; enabled: expanded; autoRepeat: false; onActivated: navigate("previous") }
    Shortcut { sequence: "PgDown"; enabled: expanded; autoRepeat: false; onActivated: navigate("next") }
    Keys.onPressed: function(event) {
        if (!expanded) return
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) {
            if (!event.isAutoRepeat) back()
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            if (!event.isAutoRepeat) navigate("activate")
        } else if (event.key === Qt.Key_Up) navigate("up")
        else if (event.key === Qt.Key_Down) navigate("down")
        else if (event.key === Qt.Key_Left) navigate("left")
        else if (event.key === Qt.Key_Right) navigate("right")
        else return
        event.accepted = true
    }
}
