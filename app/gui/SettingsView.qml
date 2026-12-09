import QtQuick 2.9
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.2
import QtQuick.Window 2.2

import StreamingPreferences 1.0
import ComputerManager 1.0
import SdlGamepadKeyNavigation 1.0
import SystemProperties 1.0
import "DisplayModes.js" as DisplayModes

Flickable {
    id: settingsPage
    objectName: qsTr("Settings")

    boundsBehavior: Flickable.OvershootBounds

    property Item promptOrigin: null
    property var pendingChoice: null
    property string promptTitle: ""
    property string promptMessage: ""
    function showPrompt(origin, title, message) {
        previousScroll = contentY
        promptTitle = title
        promptMessage = message
        promptOrigin = origin
        contentY = 0
        promptBack.forceActiveFocus(Qt.TabFocusReason)
    }
    property real previousScroll: 0
    function openReset(origin) {
        pendingChoice = null
        showPrompt(origin, qsTr("Reset Layout"), qsTr("Are you sure you want to delete your saved on-screen controls layout?"))
    }
    function confirmDisplayChoice(list, index) {
        var control = list.control
        if (control.currentIndex === index) return false
        var entry = control === resolutionComboBox ? resolutionListModel.get(index) :
                    control === fpsComboBox ? fpsListModel.get(index) : null
        if (!entry || !entry.nativeMode) return false
        pendingChoice = { list: list, index: index }
        showPrompt(list.heading, control === resolutionComboBox ? qsTr("Native Resolution Warning") : qsTr("Native FPS Warning"),
                   qsTr("Native resolution and/or FPS may not be supported by the streaming server. You will probably need to configure a matching custom display mode for the host PC manually.\n\nIf you choose to create a custom resolution in NVIDIA Control Panel to match your screen settings, please ensure you have read and understood NVIDIA's warning regarding possible monitor damage, PC instability, and other potential problems.\n\nWe are not responsible for any problems resulting from creating a custom resolution on your PC.\n\nIt may be that your monitor does not support a necessary display configuration. If so, you may try to set up a virtual monitor. Finally, if your device or host PC does not support streaming at a specific resolution or refresh rate, you're out of luck unfortunately."))
        return true
    }
    function finishPrompt(confirm) {
        var choice = pendingChoice
        var origin = promptOrigin
        promptOrigin = null
        pendingChoice = null
        contentY = previousScroll
        if (choice) {
            if (confirm) choice.list.commit(choice.index)
            else choice.list.focusFirst()
        } else {
            if (confirm) StreamingPreferences.resetScreenControllerLayout()
            if (origin) origin.forceActiveFocus(Qt.TabFocusReason)
        }
    }

    property Item editedSetting: null
    function closeEditor() {
        if (!editedSetting) return false
        var previous = editedSetting
        editedSetting = null
        previous.forceActiveFocus(Qt.TabFocusReason)
        return true
    }
    PageTransition { id: pageMotion; pageWidth: settingsColumn1.width }
    PageLayers {
        visible: !promptOrigin
        page: searchResults.visible ? searchResults : settingsColumn1
        motion: pageMotion
        scrollOffset: Math.max(0, settingsPage.contentY - page.y)
        height: Math.max(0, settingsPage.contentY + settingsPage.height - y)
        z: 1
    }
    onCategoryChanged: { editedSetting = null; pageMotion.enter(category) }
    property int category: 0
    function firstSetting(item) {
        if (!item.visible || !item.enabled) return null
        if (item instanceof SettingHeading || item instanceof CheckBox) return item
        for (var child of item.children) {
            var row = firstSetting(child)
            if (row) return row
        }
        return null
    }
    function selectCategory(index, enter) {
        searchField.clear()
        editedSetting = null
        category = index
        contentY = 0
        if (enter) {
            var row = firstSetting(settingsColumn1)
            if (row) row.forceActiveFocus(Qt.TabFocusReason)
        }
    }
    Keys.onPressed: function(event) {
        if (wide && !promptOrigin && !editedSetting && !searchEditor &&
                (event.key === Qt.Key_Left || event.key === Qt.Key_Right)) {
            var current = Window.activeFocusItem
            if (current instanceof SettingHeading || current instanceof CheckBox) {
                if (event.key === Qt.Key_Left) groupButtons.itemAt(category).forceActiveFocus(Qt.TabFocusReason)
                event.accepted = true
                return
            }
        }
        if (event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown) {
            if (promptOrigin || editedSetting || searchEditor) {
                event.accepted = true
                return
            }
            searchField.clear()
            category = Math.max(0, Math.min(5, category + (event.key === Qt.Key_PageDown ? 1 : -1)))
            contentY = 0
            event.accepted = true
        }
    }
    contentWidth: width
    property bool wide: width >= 760
    property Item searchEditor: null
    property var matches: []
    property var controllerOptions: StreamingPreferences.screenControllerSettings()
    function saveControllerOptions(opacity) {
        StreamingPreferences.saveScreenControllerSettings(controllerEnabled.checked, compactButtons.checked,
                                                           guideButton.checked, opacity === undefined ? controllerOptions.opacity : opacity)
        controllerOptions = StreamingPreferences.screenControllerSettings()
    }
    function optionLabels(row) {
        var result = []
        if (row.control && typeof row.control.textAt === "function") return optionLabels(row.control)
        if (typeof row.textAt === "function")
            for (var k = 0; k < row.count; ++k) result.push(row.textAt(k))
        else if (row.children)
            for (var child of row.children)
                if (typeof child.textAt === "function") result = result.concat(optionLabels(child))
        return result.join(" ")
    }
    function search(query) {
        var words = query.toLowerCase().trim().split(/\s+/)
        var results = []
        var groups = [basicSettingsGroupBox, audioSettingsGroupBox, gamepadSettingsGroupBox,
                      inputSettingsGroupBox, hostSettingsGroupBox, uiSettingsGroupBox, videoFormatGroupBox, advancedSettingsGroupBox]
        var sections = [qsTr("Basic Settings"), qsTr("Audio Settings"), qsTr("Gamepad Settings"),
                        qsTr("Input Settings"), qsTr("Host Settings"), qsTr("UI Settings"),
                        qsTr("Display and video format"), qsTr("Advanced Settings")]
        var categories = [0, 1, 3, 2, 4, 5, 0, 5]
        for (var i = 0; i < groups.length; ++i) {
            var section = sections[i]
            var rows = groups[i].contentItem.children[0].children
            for (var j = 0; j < rows.length; ++j) {
                var row = rows[j]
                if (row === controllerEnabled) section = qsTr("On-screen Controls Settings")
                if (row === keyboardShortcutTitle) section = qsTr("Stream controls")
                if (!(row instanceof CheckBox) && !(row instanceof SettingHeading)) continue
                if (row.available === false) continue
                var label = row.text
                var keywords = [label, row.description || "", section]
                var choice = null
                var rangeEditor = null
                for (var k = j+1; k < rows.length && (!rows[k].text || rows[k] === resFPSdesc || rows[k] === bitrateDesc); ++k) {
                    if (rows[k] instanceof RangeEditor && rows[k].heading === row) rangeEditor = rows[k]
                    if (rows[k].heading === row && rows[k].control) { choice = rows[k].control; keywords.push(optionLabels(choice)); break }
                }
                var searchable = keywords.join(" ").toLowerCase()
                if (!words.every(function(w) { return searchable.indexOf(w) >= 0 })) continue
                results.push({label: label, section: section, target: row, choice: choice, rangeEditor: rangeEditor, group: categories[i]})
            }
        }
        matches = results
        contentY = 0
    }
    function closeSearchEditor() {
        if (!searchEditor) return false
        var previous = searchEditor
        searchEditor = null
        previous.forceActiveFocus(Qt.TabFocusReason)
        return true
    }
    function clearSearch() {
        if (promptOrigin) { finishPrompt(false); return true }
        if (closeSearchEditor()) return true
        if (closeEditor()) return true
        if (!searchField.text) return false
        searchField.clear()
        return true
    }
    function reveal(match) {
        category = match.group
        searchField.clear()
        Qt.callLater(function() {
            var pos = match.target.mapToItem(settingsPage.contentItem, 0, 0)
            settingsPage.contentY = Math.max(0, Math.min(pos.y - 30, settingsPage.contentHeight - settingsPage.height))
            match.target.forceActiveFocus()
        })
    }
    readonly property real pageMargin: Math.max(14, (width - 1120)/2 + 14)
    RoundButton {
        id: backButton
        visible: !promptOrigin
        x: pageMargin; y: 12; width: 48; height: 48
        text: "‹"; font.pixelSize: 26
        Accessible.name: qsTr("Back")
        onClicked: goBack()
        background: ClearGlass { radius: 24 }
    }
    Label {
        id: pageTitle
        visible: !promptOrigin
        anchors.left: backButton.right; anchors.leftMargin: 8; anchors.verticalCenter: backButton.verticalCenter
        text: qsTr("Settings"); color: "#192d43"; font.pixelSize: 22; font.bold: true
    }
    TextField {
        id: searchField
        visible: !promptOrigin
        x: pageTitle.x + pageTitle.width + 12; width: Math.max(48, settingsPage.width - x - pageMargin - (clearQuery.visible ? 54 : 0))
        y: 10; height: 52; leftPadding: 16; font.pixelSize: 16
        color: "#192d43"; placeholderTextColor: "#44596e"
        placeholderText: qsTr("Search settings")
        onTextChanged: { searchEditor = null; editedSetting = null; if (text.trim().length) settingsPage.search(text) }
        background: Rectangle { radius: 18; color: "#14225b91"; border.width: searchField.activeFocus ? 1 : 0; border.color: "#78b5cc" }
    }
    ToolButton {
        id: clearQuery
        visible: !promptOrigin && searchField.text.length > 0
        x: searchField.x + searchField.width + 6; y: searchField.y
        width: 48; height: 48
        text: "×"; font.pixelSize: 24
        Accessible.name: qsTr("Clear search")
        onClicked: {
            searchField.clear()
            searchField.forceActiveFocus(Qt.TabFocusReason)
            Qt.inputMethod.hide()
        }
    }
    Column {
        id: searchResults
        onVisibleChanged: if (settingsPage.Window.window) pageMotion.enter(category)
        spacing: 8
        visible: !promptOrigin && searchField.text.trim().length > 0
        y: wide ? categories.y : categories.y + categories.height + 8; x: wide ? categories.x + categories.width + 22 : pageMargin; width: settingsPage.width - x - pageMargin
        Label { text: qsTr("Search results"); font.pixelSize: 22; font.bold: true }
        Repeater {
            id: resultRows
            model: searchField.text.trim().length > 0 ? settingsPage.matches : []
            Column {
                id: result
                width: searchResults.width
                property var match: modelData
                readonly property bool toggleable: match.target instanceof CheckBox
                Label {
                    visible: matches.length > 1 && matches[0].section !== matches[matches.length - 1].section &&
                             (index === 0 || matches[index - 1].section !== result.match.section)
                    leftPadding: 8; topPadding: 8
                    text: result.match.section
                    color: "#44596e"
                    font.pixelSize: 14
                }
                GlassSwitch {
                    width: parent.width; visible: result.toggleable
                    text: result.match.label; enabled: result.match.target.enabled
                    description: result.match.target.description
                    readout: result.match.target.readout
                    checked: result.toggleable && result.match.target.checked
                    onClicked: { result.match.target.checked = checked; result.match.target.clicked() }
                }
                SettingHeading {
                    id: searchHeading
                    visible: !result.toggleable
                    text: result.match.label; enabled: result.match.target.enabled
                    description: result.match.target.description || ""
                    readout: result.match.target.readout || ""
                    expanded: searchEditor === this
                    onClicked: {
                        if (result.match.target === resetLayoutRow) openReset(this)
                        else if (result.match.choice || result.match.rangeEditor) searchEditor = expanded ? null : this
                        else { reveal(result.match); if (result.match.target.clicked) result.match.target.clicked() }
                    }
                }
                SettingChoices { confirmSelection: settingsPage.confirmDisplayChoice; heading: searchHeading; control: result.match.choice; onSelected: closeSearchEditor() }
                Loader {
                    width: parent.width
                    active: !!result.match.rangeEditor
                    sourceComponent: RangeEditor {
                        heading: searchHeading
                        bitrate: result.match.rangeEditor.bitrate
                        defaultLabel: result.match.rangeEditor.defaultLabel
                        onRestoreDefault: { result.match.rangeEditor.restoreDefault(); closeSearchEditor() }
                        minimum: result.match.rangeEditor.minimum
                        maximum: result.match.rangeEditor.maximum
                        savedValue: result.match.rangeEditor.savedValue
                        onAccepted: function(amount) {
                            result.match.rangeEditor.accepted(amount)
                            closeSearchEditor()
                        }
                    }
                }
            }
        }
        Label { visible: settingsPage.matches.length === 0; text: qsTr("No matching settings") }
    }
    Column {
        id: promptPage
        function moveFocus(forward) {
            var next = forward ? promptAccept : promptBack
            next.forceActiveFocus(Qt.TabFocusReason)
        }
        visible: !!promptOrigin
        x: pageMargin; y: 10; width: parent.width - pageMargin * 2
        spacing: 12
        ClearGlass {
            width: parent.width; height: 64; radius: 26
            Button {
                id: promptBack
                Keys.onDownPressed: promptPage.moveFocus(true)
                Keys.onUpPressed: promptPage.moveFocus(false)
                Keys.onTabPressed: function(event) { promptPage.moveFocus(!(event.modifiers & Qt.ShiftModifier)) }
                Keys.onBacktabPressed: promptPage.moveFocus(false)
                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter
                height: 48; text: "‹  " + qsTr("Back")
                onClicked: finishPrompt(false)
            }
            Label {
                anchors.left: promptBack.right; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter
                text: promptTitle; font.pixelSize: 22; font.bold: true
            }
        }
        Label {
            width: parent.width; padding: 8; wrapMode: Text.Wrap
            text: promptMessage
        }
        ItemDelegate {
            id: promptAccept
            Keys.onDownPressed: promptPage.moveFocus(true)
            Keys.onUpPressed: promptPage.moveFocus(false)
            Keys.onTabPressed: function(event) { promptPage.moveFocus(!(event.modifiers & Qt.ShiftModifier)) }
            Keys.onBacktabPressed: promptPage.moveFocus(false)
            width: parent.width; implicitHeight: 52; leftPadding: 16; text: pendingChoice ? qsTr("Save") : qsTr("Reset")
            background: ClearGlass { radius: 18; color: "#1affffff"; border.color: parent.visualFocus ? "#84bbd0" : "#d9ffffff" }
            onClicked: finishPrompt(true)
        }
    }
    contentHeight: promptOrigin ? Math.max(height, promptPage.implicitHeight + 20) : searchResults.visible ? searchResults.y + searchResults.height + 24 :
                   Math.max(settingsColumn1.y + settingsColumn1.height, categories.y + categories.height) + 24
    clip: true

    ClearGlass {
        id: categoryThumb
        readonly property Item selected: groupButtons.count > category ? groupButtons.itemAt(category) : null
        visible: categories.visible && !searchResults.visible && !!selected
        radius: 28
        color: "#3682bceb"
        x: categories.x + slideX.value
        y: categories.y + slideY.value
        width: Math.max(1, slideWidth.value)
        height: Math.max(1, slideHeight.value)
        SpringPosition { id: slideX; target: categoryThumb.selected ? categoryThumb.selected.x : 0 }
        SpringPosition { id: slideY; target: categoryThumb.selected ? categoryThumb.selected.y : 0 }
        SpringPosition { id: slideWidth; target: categoryThumb.selected ? categoryThumb.selected.width : 1 }
        SpringPosition { id: slideHeight; target: categoryThumb.selected ? categoryThumb.selected.height : 1 }
    }
    Flow {
        id: categories
        visible: !promptOrigin
        y: searchField.y + searchField.height + 12
        width: wide ? 206 : settingsPage.width - 2*pageMargin
        x: pageMargin
        padding: 5; spacing: 6
        layoutDirection: Qt.application.layoutDirection
        Repeater {
            id: groupButtons
            model: [qsTr("Video"), qsTr("Audio"), qsTr("Controls"), qsTr("Controller"), qsTr("Host"), qsTr("Interface and advanced")]
            Button {
                width: wide ? categories.width - 10 : implicitWidth
                height: Math.max(48, contentItem.implicitHeight + 20); topInset: 0; bottomInset: 0; leftPadding: 16; rightPadding: 16
                text: modelData
                palette.buttonText: "#192d43"
                palette.highlightedText: "#192d43"
                contentItem: Label {
                    text: parent.text; color: parent.highlighted ? "#192d43" : "#44596e"; font.pixelSize: 17; font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignLeft; verticalAlignment: Text.AlignVCenter
                }
                Accessible.selected: highlighted
                highlighted: !searchResults.visible && index === category
                Keys.onRightPressed: function(event) {
                    event.accepted = wide
                    if (wide) selectCategory(index, true)
                }
                onClicked: selectCategory(index, false)
                background: Rectangle {
                    color: "transparent"; radius: 24
                    border.width: parent.visualFocus ? 2 : 0
                    border.color: "#70aac3"
                }
            }
        }
    }

    ScrollBar.vertical: ScrollBar {
        anchors {
            left: parent.right
            leftMargin: -10
        }
    }

    function isChildOfFlickable(item) {
        while (item) {
            if (item.parent === contentItem) {
                return true
            }

            item = item.parent
        }
        return false
    }

    NumberAnimation on contentY {
        id: autoScrollAnimation
        duration: 100
    }

    Window.onActiveFocusItemChanged: {
        var item = Window.activeFocusItem
        if (item) {
            // Ignore non-child elements like the toolbar buttons
            if (!isChildOfFlickable(item)) {
                return
            }

            // Map the focus item's position into our content item's coordinate space
            var pos = item.mapToItem(contentItem, 0, 0)

            // Ensure some extra space is visible around the element we're scrolling to
            var scrollMargin = height > 100 ? 50 : 0

            if (pos.y - scrollMargin < contentY) {
                autoScrollAnimation.from = contentY
                autoScrollAnimation.to = Math.max(pos.y - scrollMargin, 0)
                autoScrollAnimation.start()
            }
            else if (pos.y + item.height + scrollMargin > contentY + height) {
                autoScrollAnimation.from = contentY
                autoScrollAnimation.to = Math.min(pos.y + item.height + scrollMargin - height, contentHeight - height)
                autoScrollAnimation.start()
            }
        }
    }

    StackView.onActivated: {
        // This enables Tab and BackTab based navigation rather than arrow keys.
        // It is required to shift focus between controls on the settings page.
        SdlGamepadKeyNavigation.setUiNavMode(true)

        // Highlight the first item if a gamepad is connected
        if (SdlGamepadKeyNavigation.getConnectedGamepads() > 0) {
            resFPStitle.forceActiveFocus(Qt.TabFocus)
        }
    }

    StackView.onDeactivating: {
        SdlGamepadKeyNavigation.setUiNavMode(false)

        // Save the prefs so the Session can observe the changes
        StreamingPreferences.save()
    }

    Component.onDestruction: {
        // Also save preferences on destruction, since we won't get a
        // deactivating callback if the user just closes Moonbeam
        StreamingPreferences.save()
    }

    Column {
        padding: 4
        id: settingsColumn1
        visible: !promptOrigin && !searchResults.visible
        width: settingsPage.width - x - pageMargin
        x: wide ? categories.x + categories.width + 22 : pageMargin
        y: wide ? categories.y : categories.y + categories.height + 8
        spacing: 8
        Label {
            text: [qsTr("Video"), qsTr("Audio"), qsTr("Controls"), qsTr("Controller"), qsTr("Host"), qsTr("Interface and advanced")][category]
            font.pixelSize: 22; font.bold: true; color: "#192d43"
        }
        GroupBox {
            id: basicSettingsGroupBox
            visible: category === 0
            background: Item {}
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 0
            title: "<font color=\"#295f76\">" + qsTr("Basic Settings") + "</font>"
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 8

                SettingHeading {
                    id: resFPStitle
                    text: qsTr("Video resolution")
                    readout: resolutionComboBox.currentText + "  ·  " + qsTr("Applies on next connection")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                    description: resFPSdesc.text
                }
                SettingChoices { confirmSelection: settingsPage.confirmDisplayChoice; heading: resFPStitle; control: resolutionComboBox; onSelected: closeEditor() }

                Label {
                    width: parent.width
                    id: resFPSdesc
                    visible: false
                    text: qsTr("Increase to improve image clarity. Decrease for better performance on lower end devices and slower networks.")
                    font.pointSize: 9
                    wrapMode: Text.Wrap
                }

                Row {
                    visible: resFPStitle.visible && resFPStitle.expanded
                    spacing: 5
                    width: parent.width

                    AutoResizingComboBox {

                        function addDetectedResolution(friendlyNamePrefix, rect) {
                            var sizes = DisplayModes.nativeOrientations(rect.width, rect.height)
                            for (var i = 0; i < sizes.length; ++i) {
                                var prefix = friendlyNamePrefix
                                if (sizes.length > 1) prefix += " " + (i === 0 ? qsTr("Portrait") : qsTr("Landscape"))
                                insertDetectedResolution(prefix, Qt.rect(0, 0, sizes[i][0], sizes[i][1]))
                            }
                        }
                        function insertDetectedResolution(friendlyNamePrefix, rect) {
                            for (var j = 0; j < resolutionListModel.count; ++j) {
                                var entry = resolutionListModel.get(j)
                                if (rect.width === Number(entry.video_width) && rect.height === Number(entry.video_height)) return
                            }
                            resolutionListModel.append({
                                "nativeMode": true,
                                "text": friendlyNamePrefix+" ("+rect.width+"x"+rect.height+")",
                                "video_width": String(rect.width),
                                "video_height": String(rect.height)
                            })
                        }

                        Component.onCompleted: {
                            SystemProperties.refreshDisplays()
                            var presets = [
                                [qsTr("360p"), 640, 360], [qsTr("480p"), 854, 480],
                                [qsTr("720p"), 1280, 720], [qsTr("1080p"), 1920, 1080],
                                [qsTr("1440p"), 2560, 1440], [qsTr("4K"), 3840, 2160]
                            ]
                            for (var preset of presets) {
                                resolutionListModel.append({text: preset[0], video_width: String(preset[1]),
                                                           video_height: String(preset[2]), nativeMode: false})
                            }

                            // Add native and safe area resolutions for all attached displays
                            var done = false
                            for (var displayIndex = 0; !done; displayIndex++) {
                                var screenRect = SystemProperties.getNativeResolution(displayIndex);
                                var safeAreaRect = SystemProperties.getSafeAreaResolution(displayIndex);

                                if (screenRect.width === 0) {
                                    // Exceeded max count of displays
                                    done = true
                                    break
                                }

                                addDetectedResolution(qsTr("Native"), screenRect)
                                addDetectedResolution(qsTr("Native (Excluding Notch)"), safeAreaRect)
                            }

                            var displaySizes = SystemProperties.supportedDisplaySizes()
                            var limit = DisplayModes.resolutionLimit(displaySizes, SystemProperties.maximumResolution.width)
                            for (var j = resolutionListModel.count - 1; j >= 0; --j) {
                                var entry = resolutionListModel.get(j)
                                var width = Number(entry.video_width), height = Number(entry.video_height)
                                var saved = width === StreamingPreferences.width && height === StreamingPreferences.height
                                if (!entry.nativeMode && !DisplayModes.supportsPreset(width, limit, saved))
                                    resolutionListModel.remove(j)
                            }
                            for (var modeIndex = 0; modeIndex < displaySizes.length; ++modeIndex) {
                                addDetectedResolution(qsTr("Native"), displaySizes[modeIndex])
                            }

                            // load the saved width/height, and iterate through the ComboBox until a match is found
                            // and set it to that index.
                            var saved_width = StreamingPreferences.width
                            var saved_height = StreamingPreferences.height
                            var index_set = false
                            for (var i = 0; i < resolutionListModel.count; i++) {
                                var el_width = parseInt(resolutionListModel.get(i).video_width);
                                var el_height = parseInt(resolutionListModel.get(i).video_height);

                                if (saved_width === el_width && saved_height === el_height) {
                                    currentIndex = i
                                    index_set = true
                                    break
                                }
                            }

                            if (!index_set) {
                                resolutionListModel.append({text: saved_width + "x" + saved_height,
                                                            video_width: String(saved_width), video_height: String(saved_height),
                                                            nativeMode: false})
                                currentIndex = resolutionListModel.count - 1
                            }

                            // Since we don't call activate() here, we need to trigger
                            // width calculation manually
                            recalculateWidth()

                        }

                        id: resolutionComboBox
                        height: 0; opacity: 0; activeFocusOnTab: false
                        maximumWidth: parent.width / 2
                        textRole: "text"
                        model: ListModel { id: resolutionListModel }

                        function updateBitrateForSelection() {
                            var selectedWidth = parseInt(resolutionListModel.get(currentIndex).video_width)
                            var selectedHeight = parseInt(resolutionListModel.get(currentIndex).video_height)

                            // Only modify the bitrate if the values actually changed
                            if (StreamingPreferences.width !== selectedWidth || StreamingPreferences.height !== selectedHeight) {
                                StreamingPreferences.width = selectedWidth
                                StreamingPreferences.height = selectedHeight

                                if (StreamingPreferences.autoAdjustBitrate) {
                                    StreamingPreferences.bitrateKbps = StreamingPreferences.getDefaultBitrate(StreamingPreferences.width,
                                                                                                              StreamingPreferences.height,
                                                                                                              StreamingPreferences.fps,
                                                                                                              StreamingPreferences.enableYUV444);
                                }
                            }

                        }

                        // ::onActivated must be used, as it only listens for when the index is changed by a human
                        onActivated: updateBitrateForSelection()
                    }

                }
                SettingHeading {
                    id: fpsTitle
                    text: qsTr("Video frame rate")
                    description: qsTr("Increase for a smoother video stream. Decrease for better performance on lower end devices.")
                    readout: fpsComboBox.currentText + "  ·  " + qsTr("Applies on next connection")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                }
                SettingChoices { confirmSelection: settingsPage.confirmDisplayChoice; heading: fpsTitle; control: fpsComboBox; onSelected: closeEditor() }
                Row {
                    visible: fpsTitle.expanded
                    width: parent.width
                    AutoResizingComboBox {

                        function updateBitrateForSelection() {
                            // Only modify the bitrate if the values actually changed
                            var selectedFps = parseInt(model.get(fpsComboBox.currentIndex).video_fps)
                            if (StreamingPreferences.fps !== selectedFps) {
                                StreamingPreferences.fps = selectedFps

                                if (StreamingPreferences.autoAdjustBitrate) {
                                    StreamingPreferences.bitrateKbps = StreamingPreferences.getDefaultBitrate(StreamingPreferences.width,
                                                                                                              StreamingPreferences.height,
                                                                                                              StreamingPreferences.fps,
                                                                                                              StreamingPreferences.enableYUV444);
                                }
                            }

                        }

                        function appendRefreshRate(list, rate, label, nativeMode) {
                            list.append({text: label, video_fps: String(rate), nativeMode: nativeMode})
                            return list.count - 1
                        }

                        function frameRates(unlocked) {
                            var nativeRates = []
                            for (var i = 0; ; ++i) {
                                var rate = SystemProperties.getRefreshRate(i)
                                if (rate <= 0) break
                                nativeRates.push(rate)
                            }
                            return DisplayModes.frameRates(nativeRates, unlocked)
                        }

                        function reinitialize() {
                            fpsListModel.clear()
                            var rates = frameRates(StreamingPreferences.unlockFps)
                            for (var r = 0; r < rates.length; ++r) {
                                var label = [30,60,90,120].indexOf(rates[r]) < 0 ? qsTr("Native (%1 FPS)") : qsTr("%1 FPS")
                                appendRefreshRate(fpsListModel, rates[r], label.arg(rates[r]), [30,60,90,120].indexOf(rates[r]) < 0)
                            }

                            var saved_fps = StreamingPreferences.fps
                            var found = false
                            for (var i = 0; i < model.count; i++) {
                                var el_fps = parseInt(model.get(i).video_fps);

                                // Look for a matching frame rate
                                if (saved_fps === el_fps) {
                                    currentIndex = i
                                    found = true
                                    break
                                }
                            }

                            if (!found) {
                                currentIndex = appendRefreshRate(model, saved_fps, String(saved_fps), false)
                            }

                            recalculateWidth()

                        }

                        // ignore setting the index at first, and actually set it when the component is loaded
                        Component.onCompleted: {
                            reinitialize()
                        }

                        model: ListModel { id: fpsListModel }

                        id: fpsComboBox
                        height: 0; opacity: 0; activeFocusOnTab: false
                        maximumWidth: parent.width / 2
                        textRole: "text"
                        // ::onActivated must be used, as it only listens for when the index is changed by a human
                        onActivated: updateBitrateForSelection()
                    }
                }

                SettingHeading {
                    id: bitrateTitle
                    text: qsTr("Video bitrate")
                    readout: bitrateEditor.formatNumber(StreamingPreferences.bitrateKbps / 1000) + " Mbps  ·  " + qsTr("Applies on next connection")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                    description: bitrateDesc.text + "\n" + qsTr("About %1 GB per hour at this bitrate").arg(bitrateEditor.formatNumber(StreamingPreferences.bitrateKbps * .00045))
                }

                Label {
                    width: parent.width
                    id: bitrateDesc
                    visible: false
                    text: qsTr("Increase for better image quality. Decrease to improve performance on slower connections.")
                    font.pointSize: 9
                    wrapMode: Text.Wrap
                }

                RangeEditor {
                    id: bitrateEditor
                    heading: bitrateTitle
                    bitrate: true
                    savedValue: StreamingPreferences.bitrateKbps
                    maximum: 150000
                    readonly property int defaultRate: StreamingPreferences.getDefaultBitrate(StreamingPreferences.width, StreamingPreferences.height, StreamingPreferences.fps, StreamingPreferences.enableYUV444)
                    defaultLabel: qsTr("Use Default (%1 Mbps)").arg(defaultRate / 1000)
                    onAccepted: function(amount) {
                        StreamingPreferences.bitrateKbps = amount
                        StreamingPreferences.autoAdjustBitrate = false
                        closeEditor()
                    }
                    onRestoreDefault: {
                        StreamingPreferences.bitrateKbps = defaultRate
                        StreamingPreferences.autoAdjustBitrate = true
                        closeEditor()
                    }
                }
                SettingHeading {
                    id: pacingTitle
                    text: qsTr("Video frame pacing")
                    description: qsTr("Specify how to balance video latency and smoothness")
                    readout: pacingChoice.currentText + "  ·  " + qsTr("Applies on next connection")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                }
                SettingChoices { confirmSelection: settingsPage.confirmDisplayChoice; heading: pacingTitle; control: pacingChoice; onSelected: closeEditor() }
                ComboBox {
                    id: pacingChoice
                        height: 0; opacity: 0; activeFocusOnTab: false
                    visible: pacingTitle.expanded
                    model: DisplayModes.pacingLabels()
                    currentIndex: StreamingPreferences.pacingMode
                    onActivated: { StreamingPreferences.pacingMode = currentIndex; closeEditor() }
                }
                GlassSwitch {
                    id: stretchVideoSwitch
                    width: parent.width
                    text: qsTr("Stretch video to full-screen")
                    description: qsTr("Fill the screen even when the stream and the device have different aspect ratios")
                    readout: qsTr("Adjustable live from stream controls")
                    checked: StreamingPreferences.stretchVideo
                    onClicked: StreamingPreferences.stretchVideo = checked
                }
            }
        }

        GroupBox {

            id: audioSettingsGroupBox
            visible: category === 1
            background: Item {}
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 0
            title: ""
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 8

                GlassSwitch {
                    width: parent.width
                    text: qsTr("Mute the PC when streaming ends")
                    description: qsTr("Restore the original audio output, then mute it after the last stream ends. Requires a compatible Sunshine host.")
                    readout: qsTr("Applies on next connection")
                    checked: StreamingPreferences.muteHostOnExit
                    onClicked: StreamingPreferences.muteHostOnExit = checked
                }
                SettingHeading {
                    id: resAudioTitle
                    text: qsTr("Surround sound configuration")
                    description: qsTr("Enable 5.1 or 7.1 surround sound for home-theater systems")
                    readout: audioComboBox.currentText + " · " + qsTr("Applies on next connection")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                }
                SettingChoices { confirmSelection: settingsPage.confirmDisplayChoice; heading: resAudioTitle; control: audioComboBox; onSelected: closeEditor() }

                AutoResizingComboBox {
                    visible: resAudioTitle.visible && resAudioTitle.expanded
                    // ignore setting the index at first, and actually set it when the component is loaded
                    Component.onCompleted: {
                        var saved_audio = StreamingPreferences.audioConfig
                        currentIndex = 0
                        for (var i = 0; i < audioListModel.count; i++) {
                            var el_audio = audioListModel.get(i).val;
                            if (saved_audio === el_audio) {
                                currentIndex = i
                                break
                            }
                        }
                        activated(currentIndex)
                    }

                    id: audioComboBox
                        height: 0; opacity: 0; activeFocusOnTab: false
                    textRole: "text"
                    model: ListModel {
                        id: audioListModel
                        ListElement {
                            text: qsTr("Stereo")
                            val: StreamingPreferences.AC_STEREO
                        }
                        ListElement {
                            text: qsTr("5.1 surround sound")
                            val: StreamingPreferences.AC_51_SURROUND
                        }
                        ListElement {
                            text: qsTr("7.1 surround sound")
                            val: StreamingPreferences.AC_71_SURROUND
                        }
                    }
                    // ::onActivated must be used, as it only listens for when the index is changed by a human
                    onActivated : {
                        StreamingPreferences.audioConfig = audioListModel.get(currentIndex).val
                    }
                }


                GlassSwitch {
                    width: parent.width
                    available: Qt.platform.os === "windows"
                    text: qsTr("Enable system equalizer support")
                    description: qsTr("Allows audio effects to function while streaming, but may increase audio latency")
                    readout: qsTr("Applies on next connection")
                    checked: StreamingPreferences.systemEqualizer
                    onClicked: StreamingPreferences.systemEqualizer = checked
                }
            }
        }

        GroupBox {
            id: hostSettingsGroupBox
            visible: category === 4
            background: Item {}
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 0
            title: ""
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 8

                GlassSwitch {
                    id: optimizeGameSettingsCheck
                    width: parent.width
                    text: qsTr("Optimize game settings")
                    description: qsTr("Allow GFE to modify game settings for optimal streaming")
                    readout: qsTr("Applies on next connection")
                    font.pointSize:  12
                    checked: StreamingPreferences.gameOptimizations
                    onCheckedChanged: {
                        StreamingPreferences.gameOptimizations = checked
                    }
                }

                GlassSwitch {
                    id: audioPcCheck
                    width: parent.width
                    text: qsTr("Play audio on PC")
                    description: qsTr("Play audio from the computer and this device")
                    readout: qsTr("Applies on next connection")
                    font.pointSize: 12
                    checked: StreamingPreferences.playAudioOnHost
                    onCheckedChanged: {
                        StreamingPreferences.playAudioOnHost = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("You must restart any game currently in progress for this setting to take effect")
                }
            }
        }

        GroupBox {
            id: uiSettingsGroupBox
            visible: category === 5
            background: Item {}
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 0
            title: "<font color=\"#295f76\">" + qsTr("UI Settings") + "</font>"
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 8

                GlassSwitch {
                    width: parent.width
                    text: qsTr("Enable Picture-in-Picture observer mode")
                    description: qsTr("Minimize the stream to watch it while multitasking. Double-click the video to restore control.")
                    readout: qsTr("Applies on next connection")
                    checked: StreamingPreferences.pipOnMinimize
                    onClicked: StreamingPreferences.pipOnMinimize = checked
                }
                SettingHeading {
                    id: languageTitle
                    text: qsTr("Language")
                    description: qsTr("Language to use for Moonbeam")
                    readout: languageComboBox.currentText + "  ·  " + qsTr("Applies in the app")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                }
                SettingChoices { confirmSelection: settingsPage.confirmDisplayChoice; heading: languageTitle; control: languageComboBox; onSelected: closeEditor() }

                AutoResizingComboBox {
                    visible: languageTitle.visible && languageTitle.expanded
                    // ignore setting the index at first, and actually set it when the component is loaded
                    Component.onCompleted: {
                        // Keep a language selected by an earlier desktop release available.
                        for (var i = languageListModel.count - 1; i >= 0; --i) {
                            var entry = languageListModel.get(i)
                            if (entry.legacy && entry.val !== StreamingPreferences.language)
                                languageListModel.remove(i)
                        }
                        currentIndex = 0
                        for (var j = 0; j < languageListModel.count; ++j) {
                            if (languageListModel.get(j).val === StreamingPreferences.language) {
                                currentIndex = j
                                break
                            }
                        }
                    }

                    id: languageComboBox
                        height: 0; opacity: 0; activeFocusOnTab: false
                    textRole: "text"
                    model: ListModel {
                        id: languageListModel
                        ListElement { text: qsTr("Default"); val: StreamingPreferences.LANG_AUTO }
                        ListElement { text: "English"; val: StreamingPreferences.LANG_EN }
                        ListElement { text: "Italiano"; val: StreamingPreferences.LANG_IT }
                        ListElement { text: "日本語"; val: StreamingPreferences.LANG_JA }
                        ListElement { text: "Русский"; val: StreamingPreferences.LANG_RU }
                        ListElement { text: "Nederlands"; val: StreamingPreferences.LANG_NL }
                        ListElement { text: "中文(简体)"; val: StreamingPreferences.LANG_ZH_CN }
                        ListElement { text: "中文(繁體)"; val: StreamingPreferences.LANG_ZH_TW }
                        ListElement { text: "한국어"; val: StreamingPreferences.LANG_KO }
                        ListElement { text: "Español"; val: StreamingPreferences.LANG_ES }
                        ListElement { text: "Français"; val: StreamingPreferences.LANG_FR }
                        ListElement { text: "Deutsch"; val: StreamingPreferences.LANG_DE }
                        ListElement { text: "Română"; val: StreamingPreferences.LANG_RO }
                        ListElement { text: "Українська"; val: StreamingPreferences.LANG_UK }
                        ListElement { text: "Norsk bokmål"; val: StreamingPreferences.LANG_NB_NO }
                        ListElement { text: "Tiếng Việt"; val: StreamingPreferences.LANG_VI }
                        ListElement { text: "Magyar"; val: StreamingPreferences.LANG_HU }
                        ListElement { text: "Ελληνικά"; val: StreamingPreferences.LANG_EL }
                        ListElement { text: "Português do Brasil"; val: StreamingPreferences.LANG_PT_BR }
                        ListElement { text: "Čeština"; val: StreamingPreferences.LANG_CS }
                        ListElement { text: "עִבְרִית"; val: StreamingPreferences.LANG_HE }
                        ListElement { text: "Svenska"; val: StreamingPreferences.LANG_SV }
                        ListElement { text: "Bahasa Indonesia"; val: StreamingPreferences.LANG_ID }
                        ListElement { text: "Esperanto"; val: StreamingPreferences.LANG_EO }
                        ListElement { text: "Latviešu valoda"; val: StreamingPreferences.LANG_LV }
                        ListElement { text: "தமிழ்"; val: StreamingPreferences.LANG_TA }
                        ListElement { text: "ภาษาไทย"; val: StreamingPreferences.LANG_TH; legacy: true }
                        ListElement { text: "Türkçe"; val: StreamingPreferences.LANG_TR; legacy: true }
                        ListElement { text: "Português"; val: StreamingPreferences.LANG_PT; legacy: true }
                        ListElement { text: "Język polski"; val: StreamingPreferences.LANG_PL; legacy: true }
                        ListElement { text: "Български"; val: StreamingPreferences.LANG_BG; legacy: true }
                    }
                    // ::onActivated must be used, as it only listens for when the index is changed by a human
                    onActivated : {
                        // Retranslating is expensive, so only do it if the language actually changed
                        var new_language = languageListModel.get(currentIndex).val
                        if (StreamingPreferences.language !== new_language) {
                            StreamingPreferences.language = languageListModel.get(currentIndex).val
                            if (!StreamingPreferences.retranslate()) {
                                ToolTip.show(qsTr("You must restart Moonbeam for this change to take effect"), 5000)
                            }
                            else {
                                StreamingPreferences.save()
                                Qt.callLater(window.returnToLibrary)
                            }
                        }
                    }
                }

                GlassSwitch {
                    width: parent.width; text: qsTr("Use small box art")
                    readout: qsTr("Applies in the app")
                    description: qsTr("Smaller box art in the app grid allows more apps to be visible on screen")
                    checked: StreamingPreferences.smallBoxArt
                    onClicked: StreamingPreferences.smallBoxArt = checked
                }
                Label { text: qsTr("Stream controls"); font.bold: true }
                SettingHeading {
                    id: keyboardShortcutTitle
                    text: qsTr("Keyboard shortcut")
                    description: qsTr("Open the control panel during streaming")
                    readout: keyboardShortcut.currentText + "  ·  " + qsTr("Applies on next connection")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                }
                SettingChoices { heading: keyboardShortcutTitle; control: keyboardShortcut; onSelected: closeEditor() }
                ComboBox {
                    id: keyboardShortcut
                    visible: false
                    model: ["Ctrl + Alt + Shift + M", "F8"]
                    currentIndex: StreamingPreferences.islandF8 ? 1 : 0
                    onActivated: StreamingPreferences.islandF8 = currentIndex === 1
                }
                SettingHeading {
                    id: controllerShortcutTitle
                    text: qsTr("Controller shortcut")
                    description: qsTr("Open the control panel during streaming")
                    readout: controllerShortcut.currentText + "  ·  " + qsTr("Applies on next connection")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                }
                SettingChoices { heading: controllerShortcutTitle; control: controllerShortcut; onSelected: closeEditor() }
                ComboBox {
                    id: controllerShortcut
                    visible: false
                    model: ["LB + RB + Back", "LB + RB + Start"]
                    currentIndex: StreamingPreferences.islandStart ? 1 : 0
                    onActivated: StreamingPreferences.islandStart = currentIndex === 1
                }
            }
        }
        GroupBox {
            id: inputSettingsGroupBox
            visible: category === 2
            background: Item {}
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 0
            title: ""
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 8

                GlassSwitch {
                    id: absoluteTouchCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Use the touchscreen as a trackpad")
                    description: qsTr("If enabled, the touchscreen acts like a trackpad. If disabled, the touchscreen directly controls the mouse cursor.")
                    readout: qsTr("Adjustable live from stream controls")
                    font.pointSize:  12
                    checked: !StreamingPreferences.absoluteTouchMode
                    onCheckedChanged: {
                        StreamingPreferences.absoluteTouchMode = !checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("When checked, the touchscreen acts like a trackpad. When unchecked, the touchscreen will directly control the mouse pointer.")
                }

                GlassSwitch {
                    width: parent.width
                    text: qsTr("Use keyboard volume keys for PC audio")
                    readout: qsTr("Adjustable live from stream controls")
                    description: qsTr("When off, keyboard volume keys adjust the local audio volume.")
                    checked: StreamingPreferences.volumeKeysToHost
                    onClicked: StreamingPreferences.volumeKeysToHost = checked
                }
                GlassSwitch {
                    width: parent.width
                    text: qsTr("Enable back and forward mouse buttons")
                    description: qsTr("Enabling this option may break right clicking on some buggy devices")
                    readout: qsTr("Adjustable live from stream controls")
                    checked: StreamingPreferences.mouseSideButtons
                    onClicked: StreamingPreferences.mouseSideButtons = checked
                }
                GlassSwitch {
                    id: absoluteMouseCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Remote desktop mouse mode")
                    description: qsTr("This can make mouse acceleration behave more naturally for remote desktop usage, but it is incompatible with many games.")
                    readout: qsTr("Adjustable live from stream controls")
                    font.pointSize:  12
                    checked: StreamingPreferences.absoluteMouseMode
                    onCheckedChanged: {
                        StreamingPreferences.absoluteMouseMode = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 10000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("This enables seamless mouse control without capturing the client's mouse cursor. It is ideal for remote desktop usage but will not work in most games.") + " " +
                                  qsTr("You can change this in the Controls tab during a stream.") + "\n\n" +
                                  qsTr("NOTE: Due to a bug in GeForce Experience, this option may not work properly if your host PC has multiple monitors.")
                }
            }
        }

        GroupBox {
            id: gamepadSettingsGroupBox
            visible: category === 3
            background: Item {}
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 0
            title: SystemProperties.hasTouchscreen ? "<font color=\"#295f76\">" + qsTr("Gamepad Settings") + "</font>" : ""
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 8

                SettingHeading {
                    id: deadzoneTitle
                    text: qsTr("Adjust analog stick deadzone")
                    description: qsTr("Note: Some games can enforce a larger deadzone than what Moonbeam is configured to use.")
                    readout: StreamingPreferences.stickDeadzone + "% · " + qsTr("Applies on next connection")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                }
                RangeEditor {
                    id: deadzoneEditor
                    heading: deadzoneTitle; maximum: 20; savedValue: StreamingPreferences.stickDeadzone
                    onAccepted: function(percent) { StreamingPreferences.stickDeadzone = percent; closeEditor() }
                }
                GlassSwitch {
                    id: singleControllerCheck
                    width: parent.width
                    text: qsTr("Automatic gamepad presence detection")
                    description: qsTr("Unchecking this option forces a gamepad to always be present")
                    readout: qsTr("Applies on next connection")
                    font.pointSize:  12
                    checked: StreamingPreferences.multiController
                    onCheckedChanged: {
                        StreamingPreferences.multiController = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Forces a single gamepad to always stay connected to the host, even if no gamepads are actually connected to this PC.") + " " +
                                  qsTr("Only enable this option when streaming a game that doesn't support gamepads being connected after startup.")
                }

                GlassSwitch {
                    id: xboxUsbDriver
                    width: parent.width
                    available: Qt.platform.os === "windows"
                    text: qsTr("Xbox 360/One USB gamepad driver")
                    readout: qsTr("Applies on next connection")
                    description: qsTr("Enables a built-in USB driver for devices without native Xbox controller support")
                    checked: StreamingPreferences.xboxUsbDriver
                    onClicked: StreamingPreferences.xboxUsbDriver = checked
                }
                GlassSwitch {
                    width: parent.width
                    available: Qt.platform.os === "windows"
                    enabled: xboxUsbDriver.checked
                    text: qsTr("Override native Xbox gamepad support")
                    readout: qsTr("Applies on next connection")
                    description: qsTr("Use Moonbeam's USB driver for all supported gamepads, even if native Xbox controller support is present")
                    checked: StreamingPreferences.overrideXboxUsb
                    onClicked: StreamingPreferences.overrideXboxUsb = checked
                }
                GlassSwitch {
                    id: gamepadMouseCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Mouse emulation via gamepad")
                    readout: qsTr("Adjustable live from stream controls")
                    description: qsTr("Long pressing the Start button will switch the gamepad into mouse mode")
                    font.pointSize: 12
                    checked: StreamingPreferences.gamepadMouse
                    onCheckedChanged: {
                        StreamingPreferences.gamepadMouse = checked
                    }
                }

                SettingHeading {
                    id: scrollStickTitle
                    text: qsTr("Use an analog stick to scroll")
                    description: qsTr("Select an analog stick to scroll when in mouse emulation mode")
                    enabled: gamepadMouseCheck.checked
                    readout: scrollStickChoice.currentText + "  ·  " + qsTr("Adjustable live from stream controls")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                }
                SettingChoices { confirmSelection: settingsPage.confirmDisplayChoice; heading: scrollStickTitle; control: scrollStickChoice; onSelected: closeEditor() }
                ComboBox {
                    id: scrollStickChoice
                    visible: false
                    model: [qsTr("No scrolling stick"), qsTr("Scroll with left stick"), qsTr("Scroll with right stick")]
                    currentIndex: StreamingPreferences.scrollingStick
                    onActivated: StreamingPreferences.scrollingStick = currentIndex
                }
                GlassSwitch {
                    width: parent.width
                    id: deviceRumble
                    available: !!(SystemProperties.vibrationCapabilities & 1)
                    text: qsTr("Emulate rumble support with vibration")
                    readout: qsTr("Adjustable live from stream controls")
                    description: qsTr("Vibrates your device to emulate rumble if your gamepad does not support it")
                    checked: StreamingPreferences.vibrateFallback
                    onClicked: StreamingPreferences.vibrateFallback = checked
                }
                SettingHeading {
                    id: vibrationStrengthTitle
                    available: !!(SystemProperties.vibrationCapabilities & 2)
                    enabled: deviceRumble.checked
                    text: qsTr("Adjust emulated rumble intensity")
                    description: qsTr("Amplify or reduce the vibration intensity on your device")
                    readout: StreamingPreferences.vibrateFallbackStrength + "%" + "  ·  " + qsTr("Adjustable live from stream controls")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                }
                RangeEditor {
                    heading: vibrationStrengthTitle
                    savedValue: StreamingPreferences.vibrateFallbackStrength
                    maximum: 200
                    onAccepted: function(percent) { StreamingPreferences.vibrateFallbackStrength = percent; closeEditor() }
                }
                GlassSwitch {
                    id: swapFaceButtonsCheck
                    width: parent.width
                    text: qsTr("Flip face buttons")
                    readout: qsTr("Adjustable live from stream controls")
                    description: qsTr("Switches the face buttons A/B and X/Y for gamepads and the on-screen controls")
                    font.pointSize: 12
                    checked: StreamingPreferences.swapFaceButtons
                    onCheckedChanged: {
                        StreamingPreferences.swapFaceButtons = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("This switches gamepads into a Nintendo-style button layout")
                }

                GlassSwitch {
                    width: parent.width
                    text: qsTr("Always control mouse with touchpad")
                    readout: qsTr("Applies on next connection")
                    description: qsTr("Forces gamepad touchpad input to control the host mouse, even when emulating a gamepad with a touchpad.")
                    checked: StreamingPreferences.gamepadTouchpadMouse
                    onClicked: StreamingPreferences.gamepadTouchpadMouse = checked
                }
                GlassSwitch {
                    width: parent.width
                    text: qsTr("Allow use of gamepad motion sensors")
                    readout: qsTr("Applies on next connection")
                    description: qsTr("Enables supported hosts to request motion sensor data when emulating a gamepad with motion sensors. Disabling may slightly reduce power and network usage if motion sensors are not being used in game.")
                    checked: StreamingPreferences.gamepadMotionSensors
                    onClicked: StreamingPreferences.gamepadMotionSensors = checked
                }
                GlassSwitch {
                    width: parent.width
                    available: SystemProperties.hasDeviceMotionSensors
                    text: qsTr("Emulate gamepad motion sensor support")
                    readout: qsTr("Applies on next connection")
                    description: qsTr("Use this device’s motion sensors when the first gamepad has none available. The host may present the gamepad as a PlayStation controller.")
                    checked: StreamingPreferences.deviceMotionFallback
                    onClicked: StreamingPreferences.deviceMotionFallback = checked
                }
                Label { visible: SystemProperties.hasTouchscreen; text: qsTr("On-screen Controls Settings"); font.bold: true }
                GlassSwitch {
                    id: controllerEnabled
                    width: parent.width
                    available: SystemProperties.hasTouchscreen
                    text: qsTr("Show on-screen controls")
                    readout: qsTr("Adjustable live from stream controls")
                    description: qsTr("Show virtual controller overlay on touchscreen")
                    checked: controllerOptions.enabled
                    onClicked: saveControllerOptions()
                }
                GlassSwitch {
                    width: parent.width
                    available: SystemProperties.hasTouchscreen && !!(SystemProperties.vibrationCapabilities & 1)
                    enabled: controllerEnabled.checked
                    text: qsTr("Enable vibration")
                    readout: qsTr("Adjustable live from stream controls")
                    description: qsTr("Vibrates your device to emulate rumble for the on-screen controls")
                    checked: StreamingPreferences.vibrateScreenGamepad
                    onClicked: StreamingPreferences.vibrateScreenGamepad = checked
                }
                GlassSwitch {
                    id: compactButtons
                    width: parent.width
                    available: SystemProperties.hasTouchscreen
                    text: qsTr("Only show L3 and R3")
                    readout: qsTr("Applies on next connection")
                    description: qsTr("Hide all virtual buttons except L3 and R3")
                    enabled: controllerEnabled.checked
                    checked: controllerOptions.compact
                    onClicked: saveControllerOptions()
                }
                GlassSwitch {
                    id: guideButton
                    width: parent.width
                    available: SystemProperties.hasTouchscreen
                    text: qsTr("Show Guide Button")
                    readout: qsTr("Applies on next connection")
                    description: qsTr("Show the guide button on screen")
                    enabled: controllerEnabled.checked
                    checked: controllerOptions.guide
                    onClicked: saveControllerOptions()
                }
                SettingHeading {
                    id: opacityTitle
                    available: SystemProperties.hasTouchscreen
                    text: qsTr("Change opacity")
                    description: qsTr("Make the on-screen controls more/less transparent")
                    enabled: controllerEnabled.checked
                    readout: controllerOptions.opacity + "%" + "  ·  " + qsTr("Adjustable live from stream controls")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                }
                RangeEditor {
                    minimum: 0
                    id: opacityEditor
                    heading: opacityTitle; savedValue: controllerOptions.opacity
                    onAccepted: function(percent) { saveControllerOptions(percent); closeEditor() }
                }
                SettingHeading {
                    id: resetLayoutRow
                    available: SystemProperties.hasTouchscreen
                    text: qsTr("Clear saved on-screen controls layout")
                    readout: qsTr("Applies on next connection")
                    description: qsTr("Resets all on-screen controls to their default size and position")
                    onClicked: openReset(this)
                }
            }
        }

        GroupBox {
            id: videoFormatGroupBox
            visible: category === 0
            background: Item {}
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 0
            title: "<font color=\"#295f76\">" + qsTr("Display and video format") + "</font>"
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 8

                GlassSwitch {
                    width: parent.width
                    text: qsTr("Unlock all possible frame rates")
                    readout: qsTr("Applies in the app")
                    description: qsTr("Streaming at 90 or 120 FPS may reduce latency on high-end devices but can cause lag or instability on devices that can't support it")
                    checked: StreamingPreferences.unlockFps
                    onClicked: {
                        StreamingPreferences.unlockFps = checked
                        if (!checked) StreamingPreferences.fps = DisplayModes.afterLock(fpsComboBox.frameRates(false), StreamingPreferences.fps)
                        fpsComboBox.reinitialize()
                    }
                }
                GlassSwitch {
                    id: reduceRefreshRateSwitch
                    width: parent.width
                    text: qsTr("Allow refresh rate reduction")
                    description: qsTr("Lower display refresh rates can save power at the expense of some additional video latency")
                    readout: qsTr("Applies on next connection")
                    checked: StreamingPreferences.reduceRefreshRate
                    onClicked: StreamingPreferences.reduceRefreshRate = checked
                }
                SettingHeading {
                    id: resVCCTitle
                    text: qsTr("Change codec settings")
                    description: qsTr("Newer codecs can lower video bandwidth requirements if your device supports them. Codec selections may be ignored if not supported by the host software or GPU.")
                    readout: codecComboBox.currentText + "  ·  " + qsTr("Applies on next connection")
                    expanded: editedSetting === this
                    onClicked: editedSetting = expanded ? null : this
                }
                SettingChoices { confirmSelection: settingsPage.confirmDisplayChoice; heading: resVCCTitle; control: codecComboBox; onSelected: closeEditor() }

                AutoResizingComboBox {
                    visible: resVCCTitle.visible && resVCCTitle.expanded
                    id: codecComboBox
                    height: 0; opacity: 0; activeFocusOnTab: false
                    model: DisplayModes.codecLabels()
                    currentIndex: DisplayModes.codecValues.indexOf(StreamingPreferences.videoCodecConfig)
                    onActivated: function(index) { StreamingPreferences.videoCodecConfig = DisplayModes.codecValues[index] }
                }
                GlassSwitch {
                    id: enableHdr
                    width: parent.width
                    text: qsTr("Enable HDR (Experimental)")
                    description: qsTr("Stream HDR when the game and PC GPU support it. HDR requires a GPU with HEVC Main 10 encoding support.")
                    readout: qsTr("Applies on next connection")
                    available: SystemProperties.supportsHdr
                    onAvailableChanged: if (searchField.text.trim().length) settingsPage.search(searchField.text)
                    checked: StreamingPreferences.enableHdr
                    onClicked: StreamingPreferences.enableHdr = checked
                }

                GlassSwitch {
                    id: fullRangeSwitch
                    width: parent.width
                    text: qsTr("Force full range video (Experimental)")
                    description: qsTr("This will cause loss of detail in light and dark areas if your device doesn't properly display full range video content.")
                    readout: qsTr("Applies on next connection")
                    checked: StreamingPreferences.fullRange
                    onClicked: StreamingPreferences.fullRange = checked
                }

            }
        }

        GroupBox {
            id: advancedSettingsGroupBox
            visible: category === 5
            background: Item {}
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 0
            title: "<font color=\"#295f76\">" + qsTr("Advanced Settings") + "</font>"
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 8

                GlassSwitch {
                    width: parent.width
                    text: qsTr("Disable warning messages")
                    description: qsTr("Disable on-screen connection warning messages while streaming")
                    readout: qsTr("Applies on next connection")
                    checked: !StreamingPreferences.connectionWarnings
                    onClicked: StreamingPreferences.connectionWarnings = !checked
                }
                GlassSwitch {
                    id: showPerformanceOverlay
                    width: parent.width
                    text: qsTr("Show performance stats while streaming")
                    readout: qsTr("Adjustable live from stream controls")
                    description: qsTr("Display real-time stream performance information while streaming")
                    font.pointSize: 12
                    checked: StreamingPreferences.showPerformanceOverlay
                    onCheckedChanged: {
                        StreamingPreferences.showPerformanceOverlay = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Display real-time stream performance information while streaming.") + "\n\n" +
                                  qsTr("You can toggle it at any time while streaming using Ctrl+Alt+Shift+S or Select+L1+R1+X.") + "\n\n" +
                                  qsTr("The performance overlay is not supported on Steam Link or Raspberry Pi.")
                }
                GlassSwitch {
                    width: parent.width
                    text: qsTr("Show latency message after streaming")
                    readout: qsTr("Applies on next connection")
                    description: qsTr("Display a latency information message after the stream ends")
                    checked: StreamingPreferences.showLatencyAfterStream
                    onClicked: StreamingPreferences.showLatencyAfterStream = checked
                }
            }
        }
    }
}
