import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.2
import QtQuick.Window 2.2

import StreamingPreferences 1.0
import ComputerManager 1.0
import SdlGamepadKeyNavigation 1.0
import SystemProperties 1.0

FocusScope {
    id: settingsPage
    objectName: qsTr("Settings")
    signal languageChanged()
    property int category: 0
    property Item openEditor: null
    onQueryChanged: openEditor = null
    property bool wide: width >= 760
    property string query: search.text.trim().toLocaleLowerCase()
    property var groups: [qsTr("Picture"), qsTr("Sound"), qsTr("Controls"), qsTr("Gamepad"), qsTr("Host"), qsTr("Interface and advanced")]
    function matches(group, title, detail) {
        if (!query.length) return group === category
        var searchable = [groups[group], title, detail || ""].join(" ").toLocaleLowerCase()
        return query.split(/\s+/).every(function(word) { return searchable.indexOf(word) >= 0 })
    }
    function handleBack() {
        if (openEditor) {
            var row = openEditor
            openEditor = null
            row.focusRow()
            return true
        }
        if (query) { search.clear(); search.forceActiveFocus(); return true }
        return false
    }
    function focusCategory() {
        var button = categoryButtons.itemAt(category)
        if (button) button.forceActiveFocus()
    }
    function focusFirstSetting() {
        for (var i = 0; i < cards.children.length; ++i) {
            var row = cards.children[i]
            if (row.visible && row.enabled && (row instanceof SettingChoice || row instanceof SettingSwitch)) {
                if (row instanceof SettingChoice) row.focusRow()
                else row.forceActiveFocus()
                list.contentY = 0
                return
            }
        }
    }
    Keys.onLeftPressed: function(event) {
        event.accepted = wide && !openEditor && !query && !search.activeFocus
        if (event.accepted) focusCategory()
    }
    function selectGroup(i) {
        search.clear()
        openEditor = null
        if (category !== i) {
            slide.from = i > category ? 26 : -26
            category = i
            if (!SystemProperties.reducedMotion) transition.restart()
        }
        list.contentY = 0
    }
    StackView.onActivated: {
        SdlGamepadKeyNavigation.setUiNavMode(true)
        if (SdlGamepadKeyNavigation.getConnectedGamepads() > 0) search.forceActiveFocus()
    }
    StackView.onDeactivating: { SdlGamepadKeyNavigation.setUiNavMode(false); StreamingPreferences.save() }
    Component.onDestruction: StreamingPreferences.save()
    Item {
        id: frame
        width: Math.min(settingsPage.width - 32, 1120)
        anchors.horizontalCenter: parent.horizontalCenter
        height: parent.height
        GlassButton {
            id: backButton
            y: 10; width: 48; height: 48; corner: 24; text: "‹"
            Accessible.name: qsTr("Back")
            onClicked: window.goBack()
        }
        TextField {
            id: search
            objectName: "settingsSearch"
            x: 60; y: 10; width: parent.width-60; height: 50; leftPadding: 19; rightPadding: clearSearch.visible ? 54 : 19
            placeholderText: qsTr("Search settings")
            onTextChanged: list.contentY = 0
            background: GlassSurface { radius: 25; focused: search.activeFocus }
        }
        GlassButton {
            id: clearSearch
            visible: search.text.length > 0
            width: 48; height: 48; corner: 24
            anchors.right: search.right; anchors.verticalCenter: search.verticalCenter
            text: "×"; Accessible.name: qsTr("Clear search")
            onClicked: { search.clear(); search.forceActiveFocus() }
        }
        GlassSurface {
            id: selectedGroup
            property Item targetButton: null
            x: categoryRail.x + (targetButton ? targetButton.x : 0)
            y: categoryRail.y + (targetButton ? targetButton.y : 0)
            width: targetButton ? targetButton.width : 0
            height: targetButton ? targetButton.height : 0
            radius: 24; tint: "#6684d2e6"; visible: !query && targetButton !== null
            Behavior on x { enabled: !SystemProperties.reducedMotion; SpringAnimation { spring: 2.15; damping: .52 } }
            Behavior on y { enabled: !SystemProperties.reducedMotion; SpringAnimation { spring: 2.15; damping: .52 } }
            Behavior on width { enabled: !SystemProperties.reducedMotion; SpringAnimation { spring: 2.15; damping: .52 } }
        }
        Connections { target: settingsPage; function onCategoryChanged() { categoryButtons.syncSelection() } }
        Flow {
            id: categoryRail
            y: 76; width: wide ? 206 : parent.width; spacing: 6
            Repeater {
                id: categoryButtons
                model: settingsPage.groups
                function syncSelection() { selectedGroup.targetButton = itemAt(settingsPage.category) }
                onItemAdded: Qt.callLater(syncSelection)
                delegate: GlassButton {
                    width: wide ? categoryRail.width : Math.min(categoryRail.width, Math.max(66,contentItem.implicitWidth + 32))
                    height: 48; corner: 24; text: modelData
                    background: Item {}
                    Keys.onRightPressed: function(event) {
                        event.accepted = settingsPage.wide
                        if (event.accepted) {
                            settingsPage.selectGroup(index)
                            Qt.callLater(settingsPage.focusFirstSetting)
                        }
                    }
                    onClicked: selectGroup(index)
                }
            }
        }
        Flickable {
            id: list
            y: wide ? 76 : categoryRail.y + categoryRail.height + 12
            x: wide ? 228 : 0
            width: parent.width - x
            height: parent.height - y
            clip: true; contentWidth: width; contentHeight: cards.height + 22
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Column {
                id: cards
                x: 3; width: parent.width - 14; spacing: 8
                transform: Translate { id: slideOffset }
                ParallelAnimation {
                    id: transition
                    NumberAnimation { id: slide; target: slideOffset; property: "x"; to: 0; duration: 270; easing.type: Easing.OutCubic }
                    NumberAnimation { target: cards; property: "opacity"; from: .2; to: 1; duration: 200 }
                }
                Label { height: 40; verticalAlignment: Text.AlignVCenter; text: query ? qsTr("Search results") : settingsPage.groups[category]; font.pixelSize: 22; font.weight: Font.DemiBold }
                Label {
                    id: sectionBasicSettings
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Basic Settings")
                    visible: [row_list_resolution, row_list_fps, row_seekbar_bitrate_kbps, pacingSetting, row_checkbox_stretch_video].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingChoice {
                    sectionTitle: sectionBasicSettings.text
                    id: row_list_resolution
                    objectName: "list_resolution"
                    detail: qsTr("Increase to improve image clarity. Decrease for better performance on lower end devices and slower networks.")
                    timing: qsTr("Applies on next connection")
                    owner: settingsPage
                    choices: Qt.platform.os === "windows" ? resolutionComboBox : null
                    width: parent.width
                    title: qsTr("Resolution")
                    summary: resolutionComboBox.currentText
                    visible: settingsPage.matches(0, title, searchDetails)
                    Label {
                        width: parent.width
                        id: resFPSdesc
                        text: qsTr("Setting values too high for your PC or network connection may cause lag, stuttering, or errors.")
                        font.pointSize: 9
                        wrapMode: Text.Wrap
                    }
                    Row {
                        spacing: 5
                        width: parent.width

                        AutoResizingComboBox {
                            visible: Qt.platform.os !== "windows"
                            property int lastIndexValue

                            function addDetectedResolution(friendlyNamePrefix, rect) {
                                var indexToAdd = 0
                                for (var j = 0; j < resolutionComboBox.count; j++) {
                                    var existing_width = parseInt(resolutionListModel.get(j).video_width);
                                    var existing_height = parseInt(resolutionListModel.get(j).video_height);

                                    if (rect.width === existing_width && rect.height === existing_height) {
                                        // Duplicate entry, skip
                                        indexToAdd = -1
                                        break
                                    }
                                    else if (rect.width * rect.height > existing_width * existing_height) {
                                        // Candidate entrypoint after this entry
                                        indexToAdd = j + 1
                                    }
                                }

                                // Insert this display's resolution if it's not a duplicate
                                if (indexToAdd >= 0) {
                                    resolutionListModel.insert(indexToAdd,
                                                               {
                                                                   "text": friendlyNamePrefix+" ("+rect.width+"x"+rect.height+")",
                                                                   "video_width": ""+rect.width,
                                                                   "video_height": ""+rect.height,
                                                                   "is_custom": false
                                                               })
                                }
                            }

                            // ignore setting the index at first, and actually set it when the component is loaded
                            Component.onCompleted: {
                                // Refresh display data before using it to build the list
                                SystemProperties.refreshDisplays()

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

                                var modes = SystemProperties.supportedDisplaySizes()
                                for (var k = 0; k < modes.length; ++k)
                                    addDetectedResolution(qsTr("Display"), modes[k])

                                // Prune resolutions that are over the decoder's maximum
                                var max_pixels = SystemProperties.maximumResolution.width * SystemProperties.maximumResolution.height;
                                if (max_pixels > 0) {
                                    for (var j = 0; j < resolutionComboBox.count; j++) {
                                        var existing_width = parseInt(resolutionListModel.get(j).video_width);
                                        var existing_height = parseInt(resolutionListModel.get(j).video_height);

                                        if (existing_width * existing_height > max_pixels) {
                                            resolutionListModel.remove(j)
                                            j--
                                        }
                                    }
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
                                    // We did not find a match. This must be a custom resolution.
                                    resolutionListModel.append({
                                                                   "text": qsTr("Custom")+" ("+StreamingPreferences.width+"x"+StreamingPreferences.height+")",
                                                                   "video_width": ""+StreamingPreferences.width,
                                                                   "video_height": ""+StreamingPreferences.height,
                                                                   "is_custom": true
                                                               })
                                    currentIndex = resolutionListModel.count - 1
                                }
                                else {
                                    resolutionListModel.append({
                                                                   "text": qsTr("Custom"),
                                                                   "video_width": "",
                                                                   "video_height": "",
                                                                   "is_custom": true
                                                               })
                                }

                                // Since we don't call activate() here, we need to trigger
                                // width calculation manually
                                recalculateWidth()

                                lastIndexValue = currentIndex
                            }

                            id: resolutionComboBox
                            maximumWidth: parent.width / 2
                            textRole: "text"
                            model: ListModel {
                                id: resolutionListModel
                                // Other elements may be added at runtime
                                // based on attached display resolution
                                ListElement {
                                    text: qsTr("720p")
                                    video_width: "1280"
                                    video_height: "720"
                                    is_custom: false
                                }
                                ListElement {
                                    text: qsTr("1080p")
                                    video_width: "1920"
                                    video_height: "1080"
                                    is_custom: false
                                }
                                ListElement {
                                    text: qsTr("1440p")
                                    video_width: "2560"
                                    video_height: "1440"
                                    is_custom: false
                                }
                                ListElement {
                                    text: qsTr("4K")
                                    video_width: "3840"
                                    video_height: "2160"
                                    is_custom: false
                                }
                            }

                            function updateBitrateForSelection() {
                                var selectedWidth = parseInt(resolutionListModel.get(currentIndex).video_width)
                                var selectedHeight = parseInt(resolutionListModel.get(currentIndex).video_height)

                                // Only modify the bitrate if the values actually changed
                                if (StreamingPreferences.width !== selectedWidth || StreamingPreferences.height !== selectedHeight) {
                                    StreamingPreferences.width = selectedWidth
                                    StreamingPreferences.height = selectedHeight
                                }

                                lastIndexValue = currentIndex
                            }

                            // ::onActivated must be used, as it only listens for when the index is changed by a human
                            onActivated : {
                                if (resolutionListModel.get(currentIndex).is_custom) {
                                    customResolutionDialog.open()
                                }
                                else {
                                    updateBitrateForSelection()
                                }
                            }

                            NavigableDialog {
                                id: customResolutionDialog
                                standardButtons: Dialog.Ok | Dialog.Cancel
                                onOpened: {
                                    // Force keyboard focus on the textbox so keyboard navigation works
                                    widthField.forceActiveFocus()

                                    // standardButton() was added in Qt 5.10, so we must check for it first
                                    if (customResolutionDialog.standardButton) {
                                        customResolutionDialog.standardButton(Dialog.Ok).enabled = customResolutionDialog.isInputValid()
                                    }
                                }

                                onClosed: {
                                    widthField.clear()
                                    heightField.clear()
                                }

                                onRejected: {
                                    resolutionComboBox.currentIndex = resolutionComboBox.lastIndexValue
                                }

                                function isInputValid() {
                                    // If we have text in either textbox that isn't valid,
                                    // reject the input.
                                    if ((!widthField.acceptableInput && widthField.text) ||
                                            (!heightField.acceptableInput && heightField.text)) {
                                        return false
                                    }

                                    // The textboxes need to have text or placeholder text
                                    if ((!widthField.text && !widthField.placeholderText) ||
                                            (!heightField.text && !heightField.placeholderText)) {
                                        return false
                                    }

                                    return true
                                }

                                onAccepted: {
                                    // Reject if there's invalid input
                                    if (!isInputValid()) {
                                        reject()
                                        return
                                    }

                                    var width = widthField.text ? widthField.text : widthField.placeholderText
                                    var height = heightField.text ? heightField.text : heightField.placeholderText

                                    // Find and update the custom entry
                                    for (var i = 0; i < resolutionListModel.count; i++) {
                                        if (resolutionListModel.get(i).is_custom) {
                                            resolutionListModel.setProperty(i, "video_width", width)
                                            resolutionListModel.setProperty(i, "video_height", height)
                                            resolutionListModel.setProperty(i, "text", "Custom ("+width+"x"+height+")")

                                            // Now update the bitrate using the custom resolution
                                            resolutionComboBox.currentIndex = i
                                            resolutionComboBox.updateBitrateForSelection()

                                            // Update the combobox width too
                                            resolutionComboBox.recalculateWidth()
                                            break
                                        }
                                    }
                                }

                                ColumnLayout {
                                    Label {
                                        text: qsTr("Custom resolutions are not officially supported by GeForce Experience, so it will not set your host display resolution. You will need to set it manually while in game.") + "\n\n" +
                                              qsTr("Resolutions that are not supported by your client or host PC may cause streaming errors.") + "\n"
                                        wrapMode: Label.WordWrap
                                        Layout.maximumWidth: 300
                                    }

                                    Label {
                                        text: qsTr("Enter a custom resolution:")
                                        font.bold: true
                                    }

                                    RowLayout {
                                        TextField {
                                            id: widthField
                                            maximumLength: 5
                                            inputMethodHints: Qt.ImhDigitsOnly
                                            placeholderText: resolutionListModel.get(resolutionComboBox.currentIndex).video_width
                                            validator: IntValidator{bottom:256; top:8192}
                                            focus: true

                                            onTextChanged: {
                                                // standardButton() was added in Qt 5.10, so we must check for it first
                                                if (customResolutionDialog.standardButton) {
                                                    customResolutionDialog.standardButton(Dialog.Ok).enabled = customResolutionDialog.isInputValid()
                                                }
                                            }

                                            Keys.onReturnPressed: {
                                                customResolutionDialog.accept()
                                            }

                                            Keys.onEnterPressed: {
                                                customResolutionDialog.accept()
                                            }
                                        }

                                        Label {
                                            text: "x"
                                            font.bold: true
                                        }

                                        TextField {
                                            id: heightField
                                            maximumLength: 5
                                            inputMethodHints: Qt.ImhDigitsOnly
                                            placeholderText: resolutionListModel.get(resolutionComboBox.currentIndex).video_height
                                            validator: IntValidator{bottom:256; top:8192}

                                            onTextChanged: {
                                                // standardButton() was added in Qt 5.10, so we must check for it first
                                                if (customResolutionDialog.standardButton) {
                                                    customResolutionDialog.standardButton(Dialog.Ok).enabled = customResolutionDialog.isInputValid()
                                                }
                                            }

                                            Keys.onReturnPressed: {
                                                customResolutionDialog.accept()
                                            }

                                            Keys.onEnterPressed: {
                                                customResolutionDialog.accept()
                                            }
                                        }
                                    }
                                }
                            }
                        }

                    }
                }

                SettingChoice {
                    sectionTitle: sectionBasicSettings.text
                    id: row_list_fps
                    objectName: "list_fps"
                    detail: qsTr("Increase for a smoother video stream. Decrease for better performance on lower end devices.")
                    timing: qsTr("Applies on next connection")
                    owner: settingsPage
                    choices: Qt.platform.os === "windows" ? fpsComboBox : null
                    width: parent.width
                    title: qsTr("Target frame rate")
                    summary: fpsComboBox.currentText
                    visible: settingsPage.matches(0, title, searchDetails)
                    Row {
                        width: parent.width
                        AutoResizingComboBox {
                            visible: Qt.platform.os !== "windows"
                            property int lastIndexValue

                            function updateBitrateForSelection() {
                                // Only modify the bitrate if the values actually changed
                                var selectedFps = parseInt(model.get(fpsComboBox.currentIndex).video_fps)
                                if (StreamingPreferences.fps !== selectedFps) {
                                    StreamingPreferences.fps = selectedFps
                                }

                                lastIndexValue = currentIndex
                            }

                            NavigableDialog {
                                function isInputValid() {
                                    // If we have text that isn't valid, reject the input.
                                    if (!fpsField.acceptableInput && fpsField.text) {
                                        return false
                                    }

                                    // The textbox needs to have text or placeholder text
                                    if (!fpsField.text && !fpsField.placeholderText) {
                                        return false
                                    }

                                    return true
                                }

                                id: customFpsDialog
                                standardButtons: Dialog.Ok | Dialog.Cancel
                                onOpened: {
                                    // Force keyboard focus on the textbox so keyboard navigation works
                                    fpsField.forceActiveFocus()

                                    // standardButton() was added in Qt 5.10, so we must check for it first
                                    if (customFpsDialog.standardButton) {
                                        customFpsDialog.standardButton(Dialog.Ok).enabled = customFpsDialog.isInputValid()
                                    }
                                }

                                onClosed: {
                                    fpsField.clear()
                                }

                                onRejected: {
                                    fpsComboBox.currentIndex = fpsComboBox.lastIndexValue
                                }

                                onAccepted: {
                                    // Reject if there's invalid input
                                    if (!isInputValid()) {
                                        reject()
                                        return
                                    }

                                    var fps = fpsField.text ? fpsField.text : fpsField.placeholderText

                                    // Find and update the custom entry
                                    for (var i = 0; i < fpsListModel.count; i++) {
                                        if (fpsListModel.get(i).is_custom) {
                                            fpsListModel.setProperty(i, "video_fps", fps)
                                            fpsListModel.setProperty(i, "text", qsTr("Custom (%1 FPS)").arg(fps))

                                            // Now update the bitrate using the custom resolution
                                            fpsComboBox.currentIndex = i
                                            fpsComboBox.updateBitrateForSelection()

                                            // Update the combobox width too
                                            fpsComboBox.recalculateWidth()
                                            break
                                        }
                                    }
                                }

                                ColumnLayout {
                                    Label {
                                        text: qsTr("Enter a custom frame rate:")
                                        font.bold: true
                                    }

                                    RowLayout {
                                        TextField {
                                            id: fpsField
                                            maximumLength: 4
                                            inputMethodHints: Qt.ImhDigitsOnly
                                            placeholderText: fpsComboBox.currentIndex >= 0 && fpsComboBox.currentIndex < fpsListModel.count ? fpsListModel.get(fpsComboBox.currentIndex).video_fps : ""
                                            validator: IntValidator{bottom:10; top:9999}
                                            focus: true

                                            onTextChanged: {
                                                // standardButton() was added in Qt 5.10, so we must check for it first
                                                if (customFpsDialog.standardButton) {
                                                    customFpsDialog.standardButton(Dialog.Ok).enabled = customFpsDialog.isInputValid()
                                                }
                                            }

                                            Keys.onReturnPressed: {
                                                customFpsDialog.accept()
                                            }

                                            Keys.onEnterPressed: {
                                                customFpsDialog.accept()
                                            }
                                        }
                                    }
                                }
                            }

                            function addRefreshRateOrdered(fpsListModel, refreshRate, description, custom) {
                                var indexToAdd = 0
                                for (var j = 0; j < fpsListModel.count; j++) {
                                    var existing_fps = parseInt(fpsListModel.get(j).video_fps);

                                    if (refreshRate === existing_fps || (custom && fpsListModel.get(j).is_custom)) {
                                        // Duplicate entry, skip
                                        indexToAdd = -1
                                        break
                                    }
                                    else if (refreshRate > existing_fps) {
                                        // Candidate entrypoint after this entry
                                        indexToAdd = j + 1
                                    }
                                }

                                // Insert this frame rate if it's not a duplicate
                                if (indexToAdd >= 0) {
                                    // Custom values always go at the end of the list
                                    if (custom) {
                                        indexToAdd = fpsListModel.count
                                    }

                                    fpsListModel.insert(indexToAdd,
                                                        {
                                                            "text": description,
                                                            "video_fps": ""+refreshRate,
                                                            "is_custom": custom
                                                        })
                                }

                                return indexToAdd
                            }

                            property string currentScreenName: Screen.name
                            onCurrentScreenNameChanged: if (ready && Qt.platform.os === "windows") reinitialize()
                            property bool ready: false
                            function reinitialize() {
                                if (Qt.platform.os === "windows") {
                                    fpsListModel.clear()
                                    var choices = StreamingPreferences.windowFrameRates(Window.window, StreamingPreferences.unlockFrameRates)
                                    var saved = StreamingPreferences.fps
                                    for (var k = 0; k < choices.length; ++k)
                                        addRefreshRateOrdered(fpsListModel, choices[k], qsTr("%1 FPS").arg(choices[k]), false)
                                    if (choices.indexOf(saved) < 0)
                                        addRefreshRateOrdered(fpsListModel, saved, qsTr("%1 FPS").arg(saved), false)
                                    for (var n = 0; n < fpsListModel.count; ++n)
                                        if (Number(fpsListModel.get(n).video_fps) === saved) currentIndex = n
                                    if (StreamingPreferences.unlockFrameRates)
                                        addRefreshRateOrdered(fpsListModel, "", qsTr("Custom"), true)
                                    lastIndexValue = currentIndex
                                    recalculateWidth()
                                    return
                                }
                                // Add native refresh rate for all attached displays
                                var done = false
                                for (var displayIndex = 0; !done; displayIndex++) {
                                    var refreshRate = SystemProperties.getRefreshRate(displayIndex);
                                    if (refreshRate === 0) {
                                        // Exceeded max count of displays
                                        done = true
                                        break
                                    }

                                    addRefreshRateOrdered(fpsListModel, refreshRate, qsTr("%1 FPS").arg(refreshRate), false)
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

                                // If we didn't find one, add a custom frame rate for the current value
                                if (!found) {
                                    currentIndex = addRefreshRateOrdered(model, saved_fps, qsTr("Custom (%1 FPS)").arg(saved_fps), true)
                                }
                                else {
                                    addRefreshRateOrdered(model, "", qsTr("Custom"), true)
                                }

                                recalculateWidth()

                                lastIndexValue = currentIndex
                            }

                            // ignore setting the index at first, and actually set it when the component is loaded
                            Component.onCompleted: {
                                ready = true
                                reinitialize()
                                languageChanged.connect(reinitialize)
                            }

                            model: ListModel {
                                id: fpsListModel
                                // Other elements may be added at runtime
                                ListElement {
                                    text: qsTr("30 FPS")
                                    video_fps: "30"
                                    is_custom: false
                                }
                                ListElement {
                                    text: qsTr("60 FPS")
                                    video_fps: "60"
                                    is_custom: false
                                }
                            }

                            id: fpsComboBox
                            maximumWidth: parent.width / 2
                            textRole: "text"
                            // ::onActivated must be used, as it only listens for when the index is changed by a human
                            onActivated : {
                                if (model.get(currentIndex).is_custom) {
                                    customFpsDialog.open()
                                }
                                else {
                                    updateBitrateForSelection()
                                }
                            }
                        }
                    }
                }

                SettingChoice {
                    sectionTitle: sectionBasicSettings.text
                    id: row_seekbar_bitrate_kbps
                    objectName: "seekbar_bitrate_kbps"
                    detail: qsTr("Increase for better image quality. Decrease to improve performance on slower connections.") + "\n" + qsTr("About %1 GB per hour at this bitrate").arg(Number((StreamingPreferences.bitrateKbps * 0.00045).toFixed(1)).toLocaleString(Qt.locale(), 'f', Math.round(StreamingPreferences.bitrateKbps * 0.0045) % 10 ? 1 : 0))
                    timing: qsTr("Applies on next connection")
                    owner: settingsPage
                    width: parent.width
                    title: qsTr("Bitrate")
                    summary: (StreamingPreferences.bitrateKbps / 1000) + " Mbps"
                    visible: settingsPage.matches(0, title, searchDetails)
                    Label {
                        width: parent.width
                        id: bitrateTitle
                        text: qsTr("Video bitrate:")
                        font.pointSize: 12
                        wrapMode: Text.Wrap
                        visible: false
                    }
                    Label {
                        width: parent.width
                        id: bitrateDesc
                        text: qsTr("Lower the bitrate on slower connections. Raise the bitrate to increase image quality.")
                        font.pointSize: 9
                        wrapMode: Text.Wrap
                    }
                    Row {
                        width: parent.width
                        spacing: 5

                        Slider {
                            id: slider

                            value: StreamingPreferences.bitrateKbps

                            stepSize: 500
                            from : 500
                            to: StreamingPreferences.unlockBitrate ? 500000 : 150000

                            snapMode: "SnapOnRelease"
                            width: Math.min(bitrateDesc.implicitWidth, parent.width - (resetBitrateButton.visible ? resetBitrateButton.width + parent.spacing : 0))

                            onValueChanged: {
                                bitrateTitle.text = qsTr("Video bitrate: %1 Mbps").arg(value / 1000.0)
                                StreamingPreferences.bitrateKbps = value
                            }

                            onMoved: {
                                StreamingPreferences.autoAdjustBitrate = false
                            }

                            Component.onCompleted: {
                                // Refresh the text after translations change
                                languageChanged.connect(valueChanged)
                            }
                        }

                        Button {
                            id: resetBitrateButton
                            text: qsTr("Use Default (%1 Mbps)").arg(StreamingPreferences.getDefaultBitrate(StreamingPreferences.width, StreamingPreferences.height, StreamingPreferences.fps, StreamingPreferences.enableYUV444) / 1000.0)
                            visible: StreamingPreferences.bitrateKbps !== StreamingPreferences.getDefaultBitrate(StreamingPreferences.width, StreamingPreferences.height, StreamingPreferences.fps, StreamingPreferences.enableYUV444)
                            onClicked: {
                                var defaultBitrate = StreamingPreferences.getDefaultBitrate(StreamingPreferences.width, StreamingPreferences.height, StreamingPreferences.fps, StreamingPreferences.enableYUV444)
                                StreamingPreferences.bitrateKbps = defaultBitrate
                                StreamingPreferences.autoAdjustBitrate = false
                                slider.value = defaultBitrate
                            }
                        }
                    }
                }

                SettingChoice {
                    sectionTitle: sectionBasicSettings.text
                    objectName: "frame_pacing"
                    detail: qsTr("Specify how to balance video latency and smoothness")
                    timing: qsTr("Applies on next connection")
                    id: pacingSetting
                    owner: settingsPage
                    width: parent.width
                    title: qsTr("Frame pacing")
                    property var choices: [qsTr("Lowest latency"), qsTr("Balanced"), qsTr("Cap FPS"), qsTr("Smoothest video")]
                    summary: choices[StreamingPreferences.pacingMode]
                    visible: settingsPage.matches(0, title, searchDetails)
                    Flow {
                        width: parent.width; spacing: 6
                        Repeater {
                            model: pacingSetting.choices
                            delegate: GlassButton {
                                text: modelData
                                implicitWidth: contentItem.implicitWidth + 20
                                tint: index === StreamingPreferences.pacingMode ? "#5584d2e6" : "#24ffffff"
                                onClicked: StreamingPreferences.pacingMode = index
                            }
                        }
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionBasicSettings.text
                    id: row_checkbox_stretch_video
                    objectName: "checkbox_stretch_video"
                    detail: qsTr("Fill the screen even when the stream and the device have different aspect ratios")
                    timing: qsTr("Adjustable live from stream controls")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(0, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Stretch video to fill window")
                    checked: StreamingPreferences.stretchVideo
                    onToggled: StreamingPreferences.stretchVideo = checked
                }

                Label {
                    id: sectionDisplayAndVideoFormat
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Display and video format")
                    visible: [row_checkbox_unlock_fps, row_checkbox_reduce_refresh_rate, row_video_format, enableHdr, row_checkbox_full_range].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingSwitch {
                    sectionTitle: sectionDisplayAndVideoFormat.text
                    id: row_checkbox_unlock_fps
                    objectName: "checkbox_unlock_fps"
                    detail: qsTr("Streaming at 90 or 120 FPS may reduce latency on high-end devices but can cause lag or instability on devices that can't support it")
                    timing: qsTr("Applies in the app")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(0, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Unlock additional frame rates")
                    checked: StreamingPreferences.unlockFrameRates
                    onToggled: {
                        StreamingPreferences.unlockFrameRates = checked
                        if (!checked) {
                            var choices = StreamingPreferences.windowFrameRates(Window.window, false)
                            var saved = StreamingPreferences.fps
                            var next = choices[0]
                            for (var i = 0; i < choices.length; ++i)
                                if (choices[i] <= saved) next = choices[i]
                            StreamingPreferences.fps = next
                        }
                        fpsComboBox.reinitialize()
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionDisplayAndVideoFormat.text
                    id: row_checkbox_reduce_refresh_rate
                    objectName: "checkbox_reduce_refresh_rate"
                    detail: qsTr("Lower display refresh rates can save power at the expense of some additional video latency")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(0, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Prefer a lower matching refresh rate in exclusive fullscreen")
                    checked: StreamingPreferences.preferLowerRefreshRate
                    onToggled: StreamingPreferences.preferLowerRefreshRate = checked
                }

                SettingChoice {
                    sectionTitle: sectionDisplayAndVideoFormat.text
                    id: row_video_format
                    objectName: "video_format"
                    detail: qsTr("Newer codecs can lower video bandwidth requirements if your device supports them. Codec selections may be ignored if not supported by the host software or GPU.")
                    timing: qsTr("Applies on next connection")
                    owner: settingsPage
                    choices: Qt.platform.os === "windows" ? codecComboBox : null
                    width: parent.width
                    title: qsTr("Video codec")
                    summary: codecComboBox.currentText
                    visible: settingsPage.matches(0, title, searchDetails)
                    Label {
                        width: parent.width
                        id: resVCCTitle
                        text: qsTr("Video codec")
                        font.pointSize: 12
                        wrapMode: Text.Wrap
                        visible: false
                    }
                    AutoResizingComboBox {
                            visible: Qt.platform.os !== "windows"
                        // ignore setting the index at first, and actually set it when the component is loaded
                        Component.onCompleted: {
                            var saved_vcc = StreamingPreferences.videoCodecConfig

                            // Default to Automatic (relevant if HDR is enabled,
                            // where we will match none of the codecs in the list)
                            currentIndex = 0

                            for(var i = 0; i < codecListModel.count; i++) {
                                var el_vcc = codecListModel.get(i).val;
                                if (saved_vcc === el_vcc) {
                                    currentIndex = i
                                    break
                                }
                            }

                            activated(currentIndex)
                        }

                        id: codecComboBox
                        textRole: "text"
                        model: ListModel {
                            id: codecListModel
                            ListElement {
                                text: qsTr("Automatic (Recommended)")
                                val: StreamingPreferences.VCC_AUTO
                            }
                            ListElement {
                                text: qsTr("H.264")
                                val: StreamingPreferences.VCC_FORCE_H264
                            }
                            ListElement {
                                text: qsTr("HEVC (H.265)")
                                val: StreamingPreferences.VCC_FORCE_HEVC
                            }
                            ListElement {
                                text: qsTr("AV1")
                                val: StreamingPreferences.VCC_FORCE_AV1
                            }
                        }
                        // ::onActivated must be used, as it only listens for when the index is changed by a human
                        onActivated : {
                            if (enabled) {
                                StreamingPreferences.videoCodecConfig = codecListModel.get(currentIndex).val
                            }
                        }
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionDisplayAndVideoFormat.text
                    objectName: "checkbox_enable_hdr"
                    detail: qsTr("Stream HDR when the game and PC GPU support it. HDR requires a GPU with HEVC Main 10 encoding support.")
                    timing: qsTr("Applies on next connection")
                    visible: settingsPage.matches(0, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: enableHdr
                    width: parent.width
                    text: qsTr("Enable HDR")
                    font.pointSize: 12

                    enabled: SystemProperties.supportsHdr
                    checked: enabled && StreamingPreferences.enableHdr
                    onCheckedChanged: {
                        StreamingPreferences.enableHdr = checked
                    }

                    // Updating StreamingPreferences.videoCodecConfig is handled above

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: enabled ?
                                      qsTr("The stream will be HDR-capable, but some games may require an HDR monitor on your host PC to enable HDR mode.")
                                    :
                                      qsTr("HDR streaming is not supported on this PC.")
                }

                SettingSwitch {
                    sectionTitle: sectionDisplayAndVideoFormat.text
                    id: row_checkbox_full_range
                    objectName: "checkbox_full_range"
                    detail: qsTr("This will cause loss of detail in light and dark areas if your device doesn't properly display full range video content.")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(0, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Request full color range")
                    checked: StreamingPreferences.fullRangeVideo
                    onToggled: StreamingPreferences.fullRangeVideo = checked
                }

                Label {
                    id: sectionWindows2
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Windows")
                    visible: [row_windows3, row_windows4, row_windows56, row_windows58, enableYUV444, unlockBitrate].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingChoice {
                    sectionTitle: sectionWindows2.text
                    id: row_windows3
                    owner: settingsPage
                    choices: Qt.platform.os === "windows" ? windowModeComboBox : null
                    width: parent.width
                    title: qsTr("Display mode")
                    summary: windowModeComboBox.currentText
                    visible: SystemProperties.hasDesktopEnvironment && settingsPage.matches(0, title, searchDetails)
                    Label {
                        width: parent.width
                        id: windowModeTitle
                        text: qsTr("Display mode")
                        font.pointSize: 12
                        wrapMode: Text.Wrap
                        visible: false
                    }
                    AutoResizingComboBox {
                        function createModel() {
                            var model = Qt.createQmlObject('import QtQuick 2.0; ListModel {}', parent, '')

                            model.append({
                                             text: qsTr("Fullscreen"),
                                             val: StreamingPreferences.WM_FULLSCREEN
                                         })

                            model.append({
                                             text: qsTr("Borderless windowed"),
                                             val: StreamingPreferences.WM_FULLSCREEN_DESKTOP
                                         })

                            model.append({
                                             text: qsTr("Windowed"),
                                             val: StreamingPreferences.WM_WINDOWED
                                         })


                            // Set the recommended option based on the OS
                            for (var i = 0; i < model.count; i++) {
                                var thisWm = model.get(i).val;
                                if (thisWm === StreamingPreferences.recommendedFullScreenMode) {
                                    model.get(i).text += " " + qsTr("(Recommended)")
                                    model.move(i, 0, 1)
                                    break
                                }
                            }

                            return model
                        }


                        // This is used on initialization and upon retranslation
                        function reinitialize() {
                            if (!SystemProperties.hasDesktopEnvironment) {
                                // Do nothing if the control won't even be visible
                                return
                            }

                            model = createModel()
                            currentIndex = 0

                            // Set the current value based on the saved preferences
                            var savedWm = StreamingPreferences.windowMode
                            for (var i = 0; i < model.count; i++) {
                                 var thisWm = model.get(i).val;
                                 if (savedWm === thisWm) {
                                     currentIndex = i
                                     break
                                 }
                            }

                            activated(currentIndex)
                        }

                        Component.onCompleted: {
                            reinitialize()
                            languageChanged.connect(reinitialize)
                        }

                        id: windowModeComboBox
                        visible: Qt.platform.os !== "windows" && SystemProperties.hasDesktopEnvironment
                        enabled: !SystemProperties.rendererAlwaysFullScreen
                        hoverEnabled: true
                        textRole: "text"
                        onActivated: {
                            StreamingPreferences.windowMode = model.get(currentIndex).val
                        }

                        ToolTip.delay: 1000
                        ToolTip.timeout: 5000
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Fullscreen generally provides the best performance, but borderless windowed may work better with features like macOS Spaces, Alt+Tab, screenshot tools, on-screen overlays, etc.")
                    }
                }

                SettingChoice {
                    sectionTitle: sectionWindows2.text
                    id: row_windows4
                    owner: settingsPage
                    width: parent.width
                    title: qsTr("V-Sync")
                    summary: ""
                    visible: settingsPage.matches(0, title, searchDetails)
                    Row {
                        spacing: 5
                        width: parent.width

                        CheckBox {
                            id: vsyncCheck
                            hoverEnabled: true
                            text: qsTr("V-Sync")
                            font.pointSize:  12
                            checked: StreamingPreferences.enableVsync
                            onCheckedChanged: {
                                StreamingPreferences.enableVsync = checked
                            }

                            ToolTip.delay: 1000
                            ToolTip.timeout: 5000
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Disabling V-Sync allows sub-frame rendering latency, but it can display visible tearing")
                        }


                    }
                }

                SettingChoice {
                    sectionTitle: sectionWindows2.text
                    id: row_windows56
                    owner: settingsPage
                    choices: Qt.platform.os === "windows" ? decoderComboBox : null
                    width: parent.width
                    title: qsTr("Video decoder")
                    summary: decoderComboBox.currentText
                    visible: settingsPage.matches(0, title, searchDetails)
                    Label {
                        width: parent.width
                        id: resVDSTitle
                        text: qsTr("Video decoder")
                        font.pointSize: 12
                        wrapMode: Text.Wrap
                        visible: false
                    }
                    AutoResizingComboBox {
                            visible: Qt.platform.os !== "windows"
                        // ignore setting the index at first, and actually set it when the component is loaded
                        Component.onCompleted: {
                            var saved_vds = StreamingPreferences.videoDecoderSelection
                            currentIndex = 0
                            for (var i = 0; i < decoderListModel.count; i++) {
                                var el_vds = decoderListModel.get(i).val;
                                if (saved_vds === el_vds) {
                                    currentIndex = i
                                    break
                                }
                            }
                            activated(currentIndex)
                        }

                        id: decoderComboBox
                        textRole: "text"
                        model: ListModel {
                            id: decoderListModel
                            ListElement {
                                text: qsTr("Automatic (Recommended)")
                                val: StreamingPreferences.VDS_AUTO
                            }
                            ListElement {
                                text: qsTr("Force software decoding")
                                val: StreamingPreferences.VDS_FORCE_SOFTWARE
                            }
                            ListElement {
                                text: qsTr("Force hardware decoding")
                                val: StreamingPreferences.VDS_FORCE_HARDWARE
                            }
                        }
                        // ::onActivated must be used, as it only listens for when the index is changed by a human
                        onActivated: {
                            if (enabled) {
                                StreamingPreferences.videoDecoderSelection = decoderListModel.get(currentIndex).val
                            }
                        }
                    }
                }

                SettingChoice {
                    sectionTitle: sectionWindows2.text
                    id: row_windows58
                    owner: settingsPage
                    choices: Qt.platform.os === "windows" ? rendererComboBox : null
                    width: parent.width
                    title: qsTr("Renderer")
                    summary: rendererComboBox.currentText
                    visible: SystemProperties.isDarwin && settingsPage.matches(0, title, searchDetails)
                    Label {
                        width: parent.width
                        id: rendererTitle
                        text: qsTr("Renderer")
                        font.pointSize: 12
                        wrapMode: Text.Wrap
                        visible: false
                    }
                    AutoResizingComboBox {
                        // ignore setting the index at first, and actually set it when the component is loaded
                        Component.onCompleted: {
                            var saved_rs = StreamingPreferences.rendererSelection

                            // Default to Automatic
                            currentIndex = 0

                            for(var i = 0; i < rendererListModel.count; i++) {
                                var el_rs = rendererListModel.get(i).val;
                                if (saved_rs === el_rs) {
                                    currentIndex = i
                                    break
                                }
                            }

                            activated(currentIndex)
                        }

                        id: rendererComboBox
                        visible: Qt.platform.os !== "windows" && SystemProperties.isDarwin
                        textRole: "text"
                        model: ListModel {
                            id: rendererListModel
                            ListElement {
                                text: qsTr("Automatic (Recommended)")
                                val: StreamingPreferences.RS_AUTO
                            }
                            ListElement {
                                text: "Vulkan"
                                val: StreamingPreferences.RS_VULKAN
                            }
                            ListElement {
                                text: "Metal"
                                val: StreamingPreferences.RS_METAL
                            }
                            ListElement {
                                text: "AVSampleBufferDisplayLayer"
                                val: StreamingPreferences.RS_AVSBDL
                            }
                        }
                        // ::onActivated must be used, as it only listens for when the index is changed by a human
                        onActivated : {
                            StreamingPreferences.rendererSelection = rendererListModel.get(currentIndex).val
                        }
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionWindows2.text
                    visible: settingsPage.matches(0, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: enableYUV444
                    width: parent.width
                    text: qsTr("Enable YUV 4:4:4")
                    font.pointSize: 12

                    checked: StreamingPreferences.enableYUV444
                    onCheckedChanged: {
                        // This is called on init, so only reset to default bitrate when checked state changes.
                        if (StreamingPreferences.enableYUV444 != checked) {
                            StreamingPreferences.enableYUV444 = checked
                        }
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: enabled ?
                                      qsTr("Good for streaming desktop and text-heavy games, but not recommended for fast-paced games.")
                                    :
                                      qsTr("YUV 4:4:4 is not supported on this PC.")
                }

                SettingSwitch {
                    sectionTitle: sectionWindows2.text
                    visible: settingsPage.matches(0, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: unlockBitrate
                    width: parent.width
                    text: qsTr("Unlock bitrate limit (Experimental)")
                    font.pointSize: 12

                    checked: StreamingPreferences.unlockBitrate
                    onCheckedChanged: {
                        StreamingPreferences.unlockBitrate = checked
                        StreamingPreferences.bitrateKbps = Math.min(StreamingPreferences.bitrateKbps, slider.to)
                        slider.value = StreamingPreferences.bitrateKbps
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("This unlocks extremely high video bitrates for use with Sunshine hosts. It should only be used when streaming over an Ethernet LAN connection.")
                }

                Label {
                    id: sectionAudioSettings
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Audio Settings")
                    visible: [row_checkbox_mute_host_audio_on_exit, row_list_audio_config, row_checkbox_enable_audiofx, row_checkbox_stream_microphone].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingSwitch {
                    sectionTitle: sectionAudioSettings.text
                    id: row_checkbox_mute_host_audio_on_exit
                    objectName: "checkbox_mute_host_audio_on_exit"
                    detail: qsTr("Restore the original audio output, then mute it after the last stream ends. Requires a compatible Sunshine host.")
                    timing: qsTr("Applies on next connection")
                    visible: settingsPage.matches(1, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    width: parent.width
                    text: qsTr("Mute host audio on exit (all hosts)")
                    checked: StreamingPreferences.muteHostAudioOnExit
                    onCheckedChanged: StreamingPreferences.muteHostAudioOnExit = checked
                }

                SettingChoice {
                    sectionTitle: sectionAudioSettings.text
                    id: row_list_audio_config
                    objectName: "list_audio_config"
                    detail: qsTr("Enable 5.1 or 7.1 surround sound for home-theater systems")
                    timing: qsTr("Applies on next connection")
                    owner: settingsPage
                    choices: Qt.platform.os === "windows" ? audioComboBox : null
                    width: parent.width
                    title: qsTr("Audio configuration")
                    summary: audioComboBox.currentText
                    visible: settingsPage.matches(1, title, searchDetails)
                    Label {
                        width: parent.width
                        id: resAudioTitle
                        text: qsTr("Audio configuration")
                        font.pointSize: 12
                        wrapMode: Text.Wrap
                        visible: false
                    }
                    AutoResizingComboBox {
                            visible: Qt.platform.os !== "windows"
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
                }

                SettingSwitch {
                    sectionTitle: sectionAudioSettings.text
                    id: row_checkbox_enable_audiofx
                    objectName: "checkbox_enable_audiofx"
                    detail: qsTr("Allows audio effects to function while streaming, but may increase audio latency")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(1, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Allow system audio effects")
                    checked: StreamingPreferences.allowSystemAudioEffects
                    onToggled: StreamingPreferences.allowSystemAudioEffects = checked
                }

                SettingSwitch {
                    sectionTitle: sectionAudioSettings.text
                    id: row_checkbox_stream_microphone
                    objectName: "checkbox_stream_microphone"
                    text: qsTr("Share this PC's microphone on new streams")
                    detail: qsTr("Requires encrypted Sunbeam and VB-CABLE on the host. Sharing stops when you leave the stream window or disconnect.")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(1, text, sectionTitle + " " + detail + " " + timing)
                    checked: StreamingPreferences.streamMicrophone
                    onToggled: StreamingPreferences.streamMicrophone = checked
                }

                Label {
                    id: sectionWindows4
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Windows")
                    visible: [muteOnFocusLossCheck].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingSwitch {
                    sectionTitle: sectionWindows4.text
                    visible: SystemProperties.hasDesktopEnvironment && settingsPage.matches(1, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: muteOnFocusLossCheck
                    width: parent.width
                    text: qsTr("Mute audio stream when Moonbeam is not the active window")
                    font.pointSize: 12
                    checked: StreamingPreferences.muteOnFocusLoss
                    onCheckedChanged: {
                        StreamingPreferences.muteOnFocusLoss = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Mutes Moonbeam's audio when you Alt+Tab out of the stream or click on a different window.")
                }

                Label {
                    id: sectionInputSettings
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Input Settings")
                    visible: [absoluteTouchCheck, row_checkbox_keyboard_volume_to_host, row_checkbox_mouse_nav_buttons, absoluteMouseCheck].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingSwitch {
                    sectionTitle: sectionInputSettings.text
                    objectName: "checkbox_touchscreen_trackpad"
                    detail: qsTr("If enabled, the touchscreen acts like a trackpad. If disabled, the touchscreen directly controls the mouse cursor.")
                    timing: qsTr("Adjustable live from stream controls")
                    visible: settingsPage.matches(2, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: absoluteTouchCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Use touchscreen as a virtual trackpad")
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

                SettingSwitch {
                    sectionTitle: sectionInputSettings.text
                    id: row_checkbox_keyboard_volume_to_host
                    objectName: "checkbox_keyboard_volume_to_host"
                    detail: qsTr("Send keyboard volume keys to the host while streaming. Turn off to keep volume control on this PC.")
                    timing: qsTr("Adjustable live from stream controls")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(2, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Send keyboard volume keys to the host")
                    checked: StreamingPreferences.volumeKeysToHost
                    onToggled: StreamingPreferences.volumeKeysToHost = checked
                }

                SettingSwitch {
                    sectionTitle: sectionInputSettings.text
                    id: row_checkbox_mouse_nav_buttons
                    objectName: "checkbox_mouse_nav_buttons"
                    detail: qsTr("Enabling this option may break right clicking on some buggy devices")
                    timing: qsTr("Adjustable live from stream controls")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(2, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Forward mouse side buttons")
                    checked: StreamingPreferences.mouseSideButtons
                    onToggled: StreamingPreferences.mouseSideButtons = checked
                }

                SettingSwitch {
                    sectionTitle: sectionInputSettings.text
                    objectName: "checkbox_absolute_mouse_mode"
                    detail: qsTr("This can make mouse acceleration behave more naturally for remote desktop usage, but it is incompatible with many games.")
                    timing: qsTr("Adjustable live from stream controls")
                    visible: settingsPage.matches(2, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: absoluteMouseCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Optimize mouse for remote desktop instead of games")
                    font.pointSize:  12
                    checked: StreamingPreferences.absoluteMouseMode
                    onCheckedChanged: {
                        StreamingPreferences.absoluteMouseMode = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 10000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("This enables seamless mouse control without capturing the client's mouse cursor. It is ideal for remote desktop usage but will not work in most games.") + " " +
                                  qsTr("Open stream controls with Ctrl+Alt+Shift+M and choose Input.") + "\n\n" +
                                  qsTr("NOTE: Due to a bug in GeForce Experience, this option may not work properly if your host PC has multiple monitors.")
                }

                Label {
                    id: sectionWindows6
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Windows")
                    visible: [row_windows20, swapMouseButtonsCheck, reverseScrollButtonsCheck].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingChoice {
                    sectionTitle: sectionWindows6.text
                    id: row_windows20
                    owner: settingsPage
                    width: parent.width
                    title: qsTr("Capture system keyboard shortcuts")
                    summary: ""
                    visible: settingsPage.matches(2, title, searchDetails)
                    Row {
                        spacing: 5
                        width: parent.width

                        CheckBox {
                            id: captureSysKeysCheck
                            hoverEnabled: true
                            text: qsTr("Capture system keyboard shortcuts")
                            font.pointSize: 12
                            enabled: SystemProperties.hasDesktopEnvironment
                            checked: StreamingPreferences.captureSysKeysMode !== StreamingPreferences.CSK_OFF || !SystemProperties.hasDesktopEnvironment

                            ToolTip.delay: 1000
                            ToolTip.timeout: 10000
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("This enables the capture of system-wide keyboard shortcuts like Alt+Tab that would normally be handled by the client OS while streaming.") + "\n\n" +
                                          qsTr("NOTE: Certain keyboard shortcuts like Ctrl+Alt+Del on Windows cannot be intercepted by any application, including Moonlight.")
                        }

                        AutoResizingComboBox {
                            // ignore setting the index at first, and actually set it when the component is loaded
                            Component.onCompleted: {
                                if (!SystemProperties.hasDesktopEnvironment) {
                                    // Do nothing if the control won't even be visible
                                    return
                                }

                                var saved_syskeysmode = StreamingPreferences.captureSysKeysMode
                                currentIndex = 0
                                for (var i = 0; i < captureSysKeysModeListModel.count; i++) {
                                    var el_syskeysmode = captureSysKeysModeListModel.get(i).val;
                                    if (saved_syskeysmode === el_syskeysmode) {
                                        currentIndex = i
                                        break
                                    }
                                }

                                activated(currentIndex)
                            }

                            enabled: captureSysKeysCheck.checked && captureSysKeysCheck.enabled
                            textRole: "text"
                            model: ListModel {
                                id: captureSysKeysModeListModel
                                ListElement {
                                    text: qsTr("in fullscreen")
                                    val: StreamingPreferences.CSK_FULLSCREEN
                                }
                                ListElement {
                                    text: qsTr("always")
                                    val: StreamingPreferences.CSK_ALWAYS
                                }
                            }

                            function updatePref() {
                                if (!enabled) {
                                    StreamingPreferences.captureSysKeysMode = StreamingPreferences.CSK_OFF
                                }
                                else {
                                    StreamingPreferences.captureSysKeysMode = captureSysKeysModeListModel.get(currentIndex).val
                                }
                            }

                            // ::onActivated must be used, as it only listens for when the index is changed by a human
                            onActivated: {
                                updatePref()
                            }

                            // This handles transition of the checkbox state
                            onEnabledChanged: {
                                updatePref()
                            }
                        }
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionWindows6.text
                    visible: settingsPage.matches(2, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: swapMouseButtonsCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Swap left and right mouse buttons")
                    font.pointSize:  12
                    checked: StreamingPreferences.swapMouseButtons
                    onCheckedChanged: {
                        StreamingPreferences.swapMouseButtons = checked
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionWindows6.text
                    visible: settingsPage.matches(2, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: reverseScrollButtonsCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Reverse mouse scrolling direction")
                    font.pointSize: 12
                    checked: StreamingPreferences.reverseScrollDirection
                    onCheckedChanged: {
                        StreamingPreferences.reverseScrollDirection = checked
                    }
                }

                Label {
                    id: sectionGamepadSettings
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Gamepad Settings")
                    visible: [row_seekbar_deadzone, singleControllerCheck, row_checkbox_usb_driver, row_checkbox_usb_bind_all, gamepadMouseCheck, scrollStickEditor, row_checkbox_vibrate_fallback, row_seekbar_vibrate_fallback_strength, swapFaceButtonsCheck, row_checkbox_gamepad_touchpad_as_mouse, row_checkbox_gamepad_motion_sensors, row_checkbox_gamepad_motion_fallback].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingChoice {
                    sectionTitle: sectionGamepadSettings.text
                    id: row_seekbar_deadzone
                    objectName: "seekbar_deadzone"
                    detail: qsTr("Note: Some games can enforce a larger deadzone than what Moonbeam is configured to use.")
                    timing: qsTr("Applies on next connection")
                    owner: settingsPage
                    width: parent.width
                    title: qsTr("Stick dead zone")
                    visible: Qt.platform.os === "windows" && settingsPage.matches(3, title, searchDetails)
                    summary: StreamingPreferences.gamepadDeadzone + "%"
                    Slider {
                        width: parent.width
                        from: 0
                        to: Math.max(20, StreamingPreferences.gamepadDeadzone)
                        stepSize: 1
                        value: StreamingPreferences.gamepadDeadzone
                        onMoved: StreamingPreferences.gamepadDeadzone = Math.round(value)
                        Accessible.name: qsTr("Stick dead zone")
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionGamepadSettings.text
                    objectName: "checkbox_multi_controller"
                    detail: qsTr("Unchecking this option forces a gamepad to always be present")
                    timing: qsTr("Applies on next connection")
                    visible: settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: singleControllerCheck
                    width: parent.width
                    text: qsTr("Automatic gamepad presence detection")
                    font.pointSize:  12
                    checked: StreamingPreferences.multiController
                    onToggled: StreamingPreferences.multiController = checked

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Forces a single gamepad to always stay connected to the host, even if no gamepads are actually connected to this PC.") + " " +
                                  qsTr("Only enable this option when streaming a game that doesn't support gamepads being connected after startup.")
                }

                SettingSwitch {
                    sectionTitle: sectionGamepadSettings.text
                    id: row_checkbox_usb_driver
                    objectName: "checkbox_usb_driver"
                    detail: qsTr("Enables a built-in USB driver for devices without native Xbox controller support")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Enable the Xbox USB gamepad driver")
                    checked: StreamingPreferences.xboxUsbDriver
                    onToggled: StreamingPreferences.xboxUsbDriver = checked
                }

                SettingSwitch {
                    sectionTitle: sectionGamepadSettings.text
                    id: row_checkbox_usb_bind_all
                    objectName: "checkbox_usb_bind_all"
                    detail: qsTr("Use Moonbeam's USB driver for all supported gamepads, even if native Xbox controller support is present")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    enabled: StreamingPreferences.xboxUsbDriver
                    text: qsTr("Use this driver for gamepads Windows already recognizes")
                    checked: StreamingPreferences.xboxUsbClaimRecognized
                    onToggled: StreamingPreferences.xboxUsbClaimRecognized = checked
                }

                SettingSwitch {
                    sectionTitle: sectionGamepadSettings.text
                    objectName: "checkbox_mouse_emulation"
                    detail: qsTr("Long pressing the Start button will switch the gamepad into mouse mode")
                    timing: qsTr("Adjustable live from stream controls")
                    visible: settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: gamepadMouseCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Enable mouse control with gamepads by holding the 'Start' button")
                    font.pointSize: 12
                    checked: StreamingPreferences.gamepadMouse
                    onCheckedChanged: {
                        StreamingPreferences.gamepadMouse = checked
                    }
                }

                SettingChoice {
                    sectionTitle: sectionGamepadSettings.text
                    objectName: "analog_scrolling"
                    detail: qsTr("Select an analog stick to scroll when in mouse emulation mode")
                    timing: qsTr("Adjustable live from stream controls")
                    id: scrollStickEditor
                    owner: settingsPage
                    width: parent.width
                    title: qsTr("Analog stick scrolling")
                    visible: Qt.platform.os === "windows" && settingsPage.matches(3, title, searchDetails)
                    property var options: [qsTr("Off"), qsTr("Right stick"), qsTr("Left stick")]
                    summary: options[StreamingPreferences.scrollStick]
                    Row {
                        spacing: 6
                        Repeater {
                            model: scrollStickEditor.options
                            delegate: GlassButton {
                                text: modelData
                                implicitWidth: contentItem.implicitWidth + 20
                                tint: index === StreamingPreferences.scrollStick ? "#5584d2e6" : "#24ffffff"
                                onClicked: StreamingPreferences.scrollStick = index
                            }
                        }
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionGamepadSettings.text
                    id: row_checkbox_vibrate_fallback
                    objectName: "checkbox_vibrate_fallback"
                    detail: qsTr("Vibrates your device to emulate rumble if your gamepad does not support it")
                    timing: qsTr("Adjustable live from stream controls")
                    width: parent.width
                    visible: SystemProperties.supportsDeviceVibration && settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Vibrate this device when the gamepad cannot")
                    checked: StreamingPreferences.deviceVibrationFallback
                    onToggled: StreamingPreferences.deviceVibrationFallback = checked
                }

                SettingChoice {
                    sectionTitle: sectionGamepadSettings.text
                    id: row_seekbar_vibrate_fallback_strength
                    objectName: "seekbar_vibrate_fallback_strength"
                    detail: qsTr("Amplify or reduce the vibration intensity on your device")
                    timing: qsTr("Adjustable live from stream controls")
                    owner: settingsPage; width: parent.width
                    visible: SystemProperties.supportsDeviceVibration && settingsPage.matches(3, title, searchDetails)
                    enabled: StreamingPreferences.deviceVibrationFallback
                    title: qsTr("Device vibration strength")
                    summary: StreamingPreferences.deviceVibrationStrength + "%"
                    Slider {
                        width: parent.width; from: 0; to: 200; stepSize: 1
                        value: StreamingPreferences.deviceVibrationStrength
                        onMoved: StreamingPreferences.deviceVibrationStrength = Math.round(value)
                        Accessible.name: qsTr("Device vibration strength")
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionGamepadSettings.text
                    objectName: "checkbox_flip_face_buttons"
                    detail: qsTr("Switches the face buttons A/B and X/Y for gamepads and the on-screen controls")
                    timing: qsTr("Adjustable live from stream controls")
                    visible: settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: swapFaceButtonsCheck
                    width: parent.width
                    text: qsTr("Swap A/B and X/Y gamepad buttons")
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

                SettingSwitch {
                    sectionTitle: sectionGamepadSettings.text
                    id: row_checkbox_gamepad_touchpad_as_mouse
                    objectName: "checkbox_gamepad_touchpad_as_mouse"
                    detail: qsTr("Forces gamepad touchpad input to control the host mouse, even when emulating a gamepad with a touchpad.")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Use gamepad touchpad as mouse")
                    checked: StreamingPreferences.gamepadPadMouse
                    onToggled: StreamingPreferences.gamepadPadMouse = checked
                }

                SettingSwitch {
                    sectionTitle: sectionGamepadSettings.text
                    id: row_checkbox_gamepad_motion_sensors
                    objectName: "checkbox_gamepad_motion_sensors"
                    detail: qsTr("Enables supported hosts to request motion sensor data when emulating a gamepad with motion sensors. Disabling may slightly reduce power and network usage if motion sensors are not being used in game.")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Gamepad motion sensors")
                    checked: StreamingPreferences.gamepadSensors
                    onToggled: StreamingPreferences.gamepadSensors = checked
                }

                SettingSwitch {
                    sectionTitle: sectionGamepadSettings.text
                    id: row_checkbox_gamepad_motion_fallback
                    objectName: "checkbox_gamepad_motion_fallback"
                    detail: qsTr("Use this PC's sensors for the first player if the controller has no active motion sensors. The host may present it as a PlayStation controller.")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: SystemProperties.supportsDeviceMotion && settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Use device motion sensors when the gamepad has none")
                    checked: StreamingPreferences.deviceMotionFallback
                    onToggled: StreamingPreferences.deviceMotionFallback = checked
                }

                Label {
                    id: sectionOnScreenControlsSettings
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("On-screen Controls Settings")
                    visible: [row_checkbox_show_onscreen_controls, row_checkbox_vibrate_osc, row_checkbox_only_show_L3R3, row_checkbox_show_guide_button, row_seekbar_osc_opacity, row_action_reset_layout].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingSwitch {
                    sectionTitle: sectionOnScreenControlsSettings.text
                    id: row_checkbox_show_onscreen_controls
                    objectName: "checkbox_show_onscreen_controls"
                    detail: qsTr("Show virtual controller overlay on touchscreen")
                    timing: qsTr("Adjustable live from stream controls")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("On-screen gamepad")
                    checked: StreamingPreferences.touchGamepadEnabled
                    onToggled: StreamingPreferences.touchGamepadEnabled = checked
                }

                SettingSwitch {
                    sectionTitle: sectionOnScreenControlsSettings.text
                    id: row_checkbox_vibrate_osc
                    objectName: "checkbox_vibrate_osc"
                    detail: qsTr("Vibrates your device to emulate rumble for the on-screen controls")
                    timing: qsTr("Adjustable live from stream controls")
                    width: parent.width
                    visible: SystemProperties.supportsDeviceVibration && settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    enabled: StreamingPreferences.touchGamepadEnabled && !StreamingPreferences.onlyStickButtons
                    text: qsTr("Game vibration on the on-screen gamepad")
                    checked: StreamingPreferences.touchGamepadVibration
                    onToggled: StreamingPreferences.touchGamepadVibration = checked
                }

                SettingSwitch {
                    sectionTitle: sectionOnScreenControlsSettings.text
                    id: row_checkbox_only_show_L3R3
                    objectName: "checkbox_only_show_L3R3"
                    detail: qsTr("Hide all virtual buttons except L3 and R3")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Show only L3 and R3")
                    checked: StreamingPreferences.onlyStickButtons
                    onToggled: StreamingPreferences.onlyStickButtons = checked
                }

                SettingSwitch {
                    sectionTitle: sectionOnScreenControlsSettings.text
                    id: row_checkbox_show_guide_button
                    objectName: "checkbox_show_guide_button"
                    detail: qsTr("Show the guide button on screen")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Show Guide button")
                    checked: StreamingPreferences.showGuideButton
                    onToggled: StreamingPreferences.showGuideButton = checked
                }

                SettingChoice {
                    sectionTitle: sectionOnScreenControlsSettings.text
                    id: row_seekbar_osc_opacity
                    objectName: "seekbar_osc_opacity"
                    detail: qsTr("Make the on-screen controls more/less transparent")
                    timing: qsTr("Adjustable live from stream controls")
                    owner: settingsPage
                    width: parent.width
                    title: qsTr("On-screen gamepad opacity")
                    visible: Qt.platform.os === "windows" && settingsPage.matches(3, title, searchDetails)
                    summary: StreamingPreferences.touchGamepadOpacity + "%"
                    Slider {
                        width: parent.width
                        from: 0
                        to: 100
                        stepSize: 1
                        value: StreamingPreferences.touchGamepadOpacity
                        onMoved: StreamingPreferences.touchGamepadOpacity = Math.round(value)
                        Accessible.name: qsTr("On-screen gamepad opacity")
                    }
                }

                SettingChoice {
                    sectionTitle: sectionOnScreenControlsSettings.text
                    id: row_action_reset_layout
                    objectName: "action_reset_layout"
                    detail: qsTr("Resets all on-screen controls to their default size and position")
                    timing: qsTr("Applies on next connection")
                    owner: settingsPage
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(3, title, searchDetails)
                    title: qsTr("Reset on-screen gamepad layout")
                    GlassButton {
                        width: parent.width
                        text: qsTr("Restore default positions and sizes")
                        onClicked: {
                            StreamingPreferences.resetTouchGamepadLayout()
                            settingsPage.openEditor = null
                        }
                    }
                }

                Label {
                    id: sectionWindows9
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Windows")
                    visible: [row_windows46, backgroundGamepadCheck].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingChoice {
                    sectionTitle: sectionWindows9.text
                    id: row_windows46
                    owner: settingsPage
                    width: parent.width
                    title: qsTr("Gamepad vibration strength")
                    visible: Qt.platform.os === "windows" && settingsPage.matches(3, title, searchDetails)
                    summary: StreamingPreferences.rumbleStrength + "%"
                    Slider {
                        width: parent.width
                        from: 0
                        to: 100
                        stepSize: 1
                        value: StreamingPreferences.rumbleStrength
                        onMoved: StreamingPreferences.rumbleStrength = Math.round(value)
                        Accessible.name: qsTr("Gamepad vibration strength")
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionWindows9.text
                    visible: SystemProperties.hasDesktopEnvironment && settingsPage.matches(3, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: backgroundGamepadCheck
                    width: parent.width
                    text: qsTr("Process gamepad input when Moonbeam is in the background")
                    font.pointSize: 12
                    checked: StreamingPreferences.backgroundGamepad
                    onCheckedChanged: {
                        StreamingPreferences.backgroundGamepad = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Allows Moonbeam to capture gamepad inputs even if it's not the current window in focus")
                }

                Label {
                    id: sectionHostSettings
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Host Settings")
                    visible: [optimizeGameSettingsCheck, audioPcCheck].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingSwitch {
                    sectionTitle: sectionHostSettings.text
                    objectName: "checkbox_enable_sops"
                    detail: qsTr("Allow the host to optimize game settings for streaming.")
                    timing: qsTr("Applies on next connection")
                    visible: settingsPage.matches(4, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: optimizeGameSettingsCheck
                    width: parent.width
                    text: qsTr("Optimize game settings for streaming")
                    font.pointSize:  12
                    checked: StreamingPreferences.gameOptimizations
                    onCheckedChanged: {
                        StreamingPreferences.gameOptimizations = checked
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionHostSettings.text
                    objectName: "checkbox_host_audio"
                    detail: qsTr("Play audio from the computer and this device")
                    timing: qsTr("Applies on next connection")
                    visible: settingsPage.matches(4, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: audioPcCheck
                    width: parent.width
                    text: qsTr("Play audio on PC")
                    font.pointSize: 12
                    checked: StreamingPreferences.playAudioOnHost
                    onToggled: StreamingPreferences.playAudioOnHost = checked

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("You must restart any game currently in progress for this setting to take effect")
                }

                Label {
                    id: sectionWindows11
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Windows")
                    visible: [quitAppAfter].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingSwitch {
                    sectionTitle: sectionWindows11.text
                    visible: settingsPage.matches(4, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: quitAppAfter
                    width: parent.width
                    text: qsTr("Quit app on host PC after ending stream")
                    font.pointSize: 12
                    checked: StreamingPreferences.quitAppAfter
                    onCheckedChanged: {
                        StreamingPreferences.quitAppAfter = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("This will close the app or game you are streaming when you end your stream. You will lose any unsaved progress!")
                }

                Label {
                    id: sectionUiSettings
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("UI Settings")
                    visible: [row_checkbox_enable_pip, row_list_languages, row_checkbox_small_icon_mode].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingSwitch {
                    sectionTitle: sectionUiSettings.text
                    id: row_checkbox_enable_pip
                    objectName: "checkbox_enable_pip"
                    detail: qsTr("Allows the stream to be viewed (but not controlled) while multitasking")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(5, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Enter picture in picture when switching away")
                    checked: StreamingPreferences.autoPictureInPicture
                    onToggled: StreamingPreferences.autoPictureInPicture = checked
                }

                SettingChoice {
                    sectionTitle: sectionUiSettings.text
                    id: row_list_languages
                    objectName: "list_languages"
                    detail: qsTr("Language to use for Moonbeam")
                    timing: qsTr("Applies in the app")
                    owner: settingsPage
                    choices: Qt.platform.os === "windows" ? languageComboBox : null
                    width: parent.width
                    title: qsTr("Language")
                    summary: languageComboBox.currentText
                    visible: settingsPage.matches(5, title, searchDetails)
                    Label {
                        width: parent.width
                        id: languageTitle
                        text: qsTr("Language")
                        font.pointSize: 12
                        wrapMode: Text.Wrap
                        visible: false
                    }
                    AutoResizingComboBox {
                            visible: Qt.platform.os !== "windows"
                        // ignore setting the index at first, and actually set it when the component is loaded
                        Component.onCompleted: {
                            var saved_language = StreamingPreferences.language
                            currentIndex = 0
                            for (var i = 0; i < languageListModel.count; i++) {
                                var el_language = languageListModel.get(i).val;
                                if (saved_language === el_language) {
                                    currentIndex = i
                                    break
                                }
                            }

                            activated(currentIndex)
                        }

                        id: languageComboBox
                        textRole: "text"
                        model: ListModel {
                            id: languageListModel
                            ListElement {
                                text: qsTr("Automatic")
                                val: StreamingPreferences.LANG_AUTO
                            }
                            ListElement {
                                text: "Deutsch" // German
                                val: StreamingPreferences.LANG_DE
                            }
                            ListElement {
                                text: "English"
                                val: StreamingPreferences.LANG_EN
                            }
                            ListElement {
                                text: "Français" // French
                                val: StreamingPreferences.LANG_FR
                            }
                            ListElement {
                                text: "简体中文" // Simplified Chinese
                                val: StreamingPreferences.LANG_ZH_CN
                            }
                            ListElement {
                                text: "Norwegian Bokmål"
                                val: StreamingPreferences.LANG_NB_NO
                            }
                            ListElement {
                                text: "русский" // Russian
                                val: StreamingPreferences.LANG_RU
                            }
                            ListElement {
                                text: "Español" // Spanish
                                val: StreamingPreferences.LANG_ES
                            }
                            ListElement {
                                text: "日本語" // Japanese
                                val: StreamingPreferences.LANG_JA
                            }
                            ListElement {
                                text: "Tiếng Việt" // Vietnamese
                                val: StreamingPreferences.LANG_VI
                            }
                            ListElement {
                                text: "ภาษาไทย" // Thai
                                val: StreamingPreferences.LANG_TH
                            }
                            ListElement {
                                text: "한국어" // Korean
                                val: StreamingPreferences.LANG_KO
                            }
                            ListElement {
                                text: "Magyar" // Hungarian
                                val: StreamingPreferences.LANG_HU
                            }
                            ListElement {
                                text: "Nederlands" // Dutch
                                val: StreamingPreferences.LANG_NL
                            }
                            ListElement {
                                text: "Svenska" // Swedish
                                val: StreamingPreferences.LANG_SV
                            }
                            ListElement {
                                text: "Türkçe" // Turkish
                                val: StreamingPreferences.LANG_TR
                            }
                            /* ListElement {
                                text: "Українська" // Ukrainian
                                val: StreamingPreferences.LANG_UK
                            } */
                            ListElement {
                                text: "繁體中文" // Traditional Chinese
                                val: StreamingPreferences.LANG_ZH_TW
                            }
                            ListElement {
                                text: "Português" // Portuguese
                                val: StreamingPreferences.LANG_PT
                            }
                            ListElement {
                                text: "Português do Brasil" // Brazilian Portuguese
                                val: StreamingPreferences.LANG_PT_BR
                            }
                            ListElement {
                                text: "Ελληνικά" // Greek
                                val: StreamingPreferences.LANG_EL
                            }
                            ListElement {
                                text: "Italiano" // Italian
                                val: StreamingPreferences.LANG_IT
                            }
                            /* ListElement {
                                text: "हिन्दी, हिंदी" // Hindi
                                val: StreamingPreferences.LANG_HI
                            } */
                            ListElement {
                                text: "Język polski" // Polish
                                val: StreamingPreferences.LANG_PL
                            }
                            ListElement {
                                text: "Čeština" // Czech
                                val: StreamingPreferences.LANG_CS
                            }
                            /* ListElement {
                                text: "עִבְרִית" // Hebrew
                                val: StreamingPreferences.LANG_HE
                            } */
                            /* ListElement {
                                text: "کرمانجیی خواروو" // Central Kurdish
                                val: StreamingPreferences.LANG_CKB
                            } */
                            /* ListElement {
                                text: "Lietuvių kalba" // Lithuanian
                                val: StreamingPreferences.LANG_LT
                            } */
                            /* ListElement {
                                text: "Eesti" // Estonian
                                val: StreamingPreferences.LANG_ET
                            } */
                            ListElement {
                                text: "Български" // Bulgarian
                                val: StreamingPreferences.LANG_BG
                            }
                            /* ListElement {
                                text: "Esperanto"
                                val: StreamingPreferences.LANG_EO
                            } */
                            ListElement {
                                text: "தமிழ்" // Tamil
                                val: StreamingPreferences.LANG_TA
                            }
                            ListElement { text: "Română"; val: StreamingPreferences.LANG_RO }
                            ListElement { text: "Bahasa Indonesia"; val: StreamingPreferences.LANG_ID }
                            ListElement { text: "Latviešu valoda"; val: StreamingPreferences.LANG_LV }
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
                                    // Force the back operation to pop any AppView pages that exist.
                                    // The AppView stops working after retranslate() for some reason.
                                    window.clearOnBack = true

                                    // Signal other controls to adjust their text
                                    languageChanged()
                                }
                            }
                        }
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionUiSettings.text
                    id: row_checkbox_small_icon_mode
                    objectName: "checkbox_small_icon_mode"
                    detail: qsTr("Smaller box art in the app grid allows more apps to be visible on screen")
                    timing: qsTr("Applies in the app")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(5, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Use small box art")
                    checked: StreamingPreferences.smallBoxArt
                    onToggled: StreamingPreferences.smallBoxArt = checked
                }

                Label {
                    id: sectionStreamControls
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Stream controls")
                    visible: [islandChordEditor, islandKeyEditor].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingChoice {
                    sectionTitle: sectionStreamControls.text
                    timing: qsTr("Applies in the app")
                    id: islandChordEditor
                    owner: settingsPage
                    width: parent.width
                    title: qsTr("Control island gamepad shortcut")
                    visible: Qt.platform.os === "windows" && settingsPage.matches(5, title, searchDetails)
                    property var options: [qsTr("LB + RB + Back"), qsTr("LB + RB + Start")]
                    summary: options[StreamingPreferences.islandChord]
                    Row {
                        spacing: 6
                        Repeater {
                            model: islandChordEditor.options
                            delegate: GlassButton {
                                text: modelData
                                implicitWidth: contentItem.implicitWidth + 20
                                tint: index === StreamingPreferences.islandChord ? "#5584d2e6" : "#24ffffff"
                                onClicked: StreamingPreferences.islandChord = index
                            }
                        }
                    }
                }

                SettingChoice {
                    sectionTitle: sectionStreamControls.text
                    timing: qsTr("Applies in the app")
                    id: islandKeyEditor
                    owner: settingsPage
                    width: parent.width
                    title: qsTr("Control island keyboard shortcut")
                    visible: Qt.platform.os === "windows" && settingsPage.matches(5, title, searchDetails)
                    property var options: [qsTr("Ctrl + Alt + Shift + M"), qsTr("F8")]
                    summary: options[StreamingPreferences.islandKey]
                    Row {
                        spacing: 6
                        Repeater {
                            model: islandKeyEditor.options
                            delegate: GlassButton {
                                text: modelData
                                implicitWidth: contentItem.implicitWidth + 20
                                tint: index === StreamingPreferences.islandKey ? "#5584d2e6" : "#24ffffff"
                                onClicked: StreamingPreferences.islandKey = index
                            }
                        }
                    }
                }

                Label {
                    id: sectionAdvancedSettings
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Advanced Settings")
                    visible: [connectionWarningsCheck, showPerformanceOverlay, row_checkbox_enable_post_stream_toast].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingSwitch {
                    sectionTitle: sectionAdvancedSettings.text
                    objectName: "checkbox_disable_warnings"
                    detail: qsTr("Disable on-screen connection warning messages while streaming")
                    timing: qsTr("Applies on next connection")
                    visible: settingsPage.matches(5, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: connectionWarningsCheck
                    width: parent.width
                    text: qsTr("Disable warning messages")
                    font.pointSize: 12
                    checked: !StreamingPreferences.connectionWarnings
                    onToggled: StreamingPreferences.connectionWarnings = !checked
                }

                SettingSwitch {
                    sectionTitle: sectionAdvancedSettings.text
                    objectName: "checkbox_enable_perf_overlay"
                    detail: qsTr("Display real-time stream performance information while streaming")
                    timing: qsTr("Adjustable live from stream controls")
                    visible: settingsPage.matches(5, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: showPerformanceOverlay
                    width: parent.width
                    text: qsTr("Show performance stats while streaming")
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

                SettingSwitch {
                    sectionTitle: sectionAdvancedSettings.text
                    id: row_checkbox_enable_post_stream_toast
                    objectName: "checkbox_enable_post_stream_toast"
                    detail: qsTr("Display a latency information message after the stream ends")
                    timing: qsTr("Applies on next connection")
                    width: parent.width
                    visible: Qt.platform.os === "windows" && settingsPage.matches(5, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    text: qsTr("Show average latency after streaming")
                    checked: StreamingPreferences.showLatencySummary
                    onToggled: StreamingPreferences.showLatencySummary = checked
                }

                Label {
                    id: sectionWindows15
                    width: parent.width; topPadding: 10; bottomPadding: 2
                    text: qsTr("Windows")
                    visible: [row_windows14, configurationWarningsCheck, discordPresenceCheck, keepAwakeCheck, enableMdns, detectNetworkBlocking].some(function(row) { return row && row.visible })
                    font.pixelSize: 14; color: "#44596e"
                }

                SettingChoice {
                    sectionTitle: sectionWindows15.text
                    id: row_windows14
                    owner: settingsPage
                    choices: Qt.platform.os === "windows" ? uiDisplayModeComboBox : null
                    width: parent.width
                    title: qsTr("GUI display mode")
                    summary: uiDisplayModeComboBox.currentText
                    visible: SystemProperties.hasDesktopEnvironment && settingsPage.matches(5, title, searchDetails)
                    Label {
                        width: parent.width
                        id: uiDisplayModeTitle
                        text: qsTr("GUI display mode")
                        font.pointSize: 12
                        wrapMode: Text.Wrap
                        visible: false
                    }
                    AutoResizingComboBox {
                        // ignore setting the index at first, and actually set it when the component is loaded
                        Component.onCompleted: {
                            if (!SystemProperties.hasDesktopEnvironment) {
                                // Do nothing if the control won't even be visible
                                return
                            }

                            var saved_uidisplaymode = StreamingPreferences.uiDisplayMode
                            currentIndex = 0
                            for (var i = 0; i < uiDisplayModeListModel.count; i++) {
                                var el_uidisplaymode = uiDisplayModeListModel.get(i).val;
                                if (saved_uidisplaymode === el_uidisplaymode) {
                                    currentIndex = i
                                    break
                                }
                            }

                            activated(currentIndex)
                        }

                        id: uiDisplayModeComboBox
                        visible: Qt.platform.os !== "windows" && SystemProperties.hasDesktopEnvironment
                        textRole: "text"
                        model: ListModel {
                            id: uiDisplayModeListModel
                            ListElement {
                                text: qsTr("Windowed")
                                val: StreamingPreferences.UI_WINDOWED
                            }
                            ListElement {
                                text: qsTr("Maximized")
                                val: StreamingPreferences.UI_MAXIMIZED
                            }
                            ListElement {
                                text: qsTr("Fullscreen")
                                val: StreamingPreferences.UI_FULLSCREEN
                            }
                        }
                        // ::onActivated must be used, as it only listens for when the index is changed by a human
                        onActivated : {
                            StreamingPreferences.uiDisplayMode = uiDisplayModeListModel.get(currentIndex).val
                        }
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionWindows15.text
                    visible: settingsPage.matches(5, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: configurationWarningsCheck
                    width: parent.width
                    text: qsTr("Show configuration warnings")
                    font.pointSize: 12
                    checked: StreamingPreferences.configurationWarnings
                    onCheckedChanged: {
                        StreamingPreferences.configurationWarnings = checked
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionWindows15.text
                    visible: SystemProperties.hasDiscordIntegration && settingsPage.matches(5, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: discordPresenceCheck
                    width: parent.width
                    text: qsTr("Discord Rich Presence integration")
                    font.pointSize: 12
                    checked: StreamingPreferences.richPresence
                    onCheckedChanged: {
                        StreamingPreferences.richPresence = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Updates your Discord status to display the name of the game you're streaming.")
                }

                SettingSwitch {
                    sectionTitle: sectionWindows15.text
                    visible: settingsPage.matches(5, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: keepAwakeCheck
                    width: parent.width
                    text: qsTr("Keep the display awake while streaming")
                    font.pointSize: 12
                    checked: StreamingPreferences.keepAwake
                    onCheckedChanged: {
                        StreamingPreferences.keepAwake = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Prevents the screensaver from starting or the display from going to sleep while streaming.")
                }

                SettingSwitch {
                    sectionTitle: sectionWindows15.text
                    visible: settingsPage.matches(5, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: enableMdns
                    width: parent.width
                    text: qsTr("Automatically find PCs on the local network (Recommended)")
                    font.pointSize: 12
                    checked: StreamingPreferences.enableMdns
                    onCheckedChanged: {
                        // This is called on init, so only do the work if we've
                        // actually changed the value.
                        if (StreamingPreferences.enableMdns != checked) {
                            StreamingPreferences.enableMdns = checked

                            // Restart polling so the mDNS change takes effect
                            if (window.pollingActive) {
                                ComputerManager.stopPollingAsync()
                                ComputerManager.startPolling()
                            }
                        }
                    }
                }

                SettingSwitch {
                    sectionTitle: sectionWindows15.text
                    visible: settingsPage.matches(5, text, sectionTitle + " " + detail + " " + timing + " " + ToolTip.text)
                    id: detectNetworkBlocking
                    width: parent.width
                    text: qsTr("Automatically detect blocked connections (Recommended)")
                    font.pointSize: 12
                    checked: StreamingPreferences.detectNetworkBlocking
                    onCheckedChanged: {
                        StreamingPreferences.detectNetworkBlocking = checked
                    }
                }
                Row {
                    visible: category === 5 && query.length === 0
                    spacing: 10
                    Label { height: 48; verticalAlignment: Text.AlignVCenter; text: qsTr("Version %1").arg(SystemProperties.versionString) }
                    GlassButton { height: 48; visible: SystemProperties.hasBrowser; text: qsTr("Help"); onClicked: helpButton.clicked() }
                    GlassButton { height: 48; visible: SystemProperties.hasBrowser; text: "Discord"; onClicked: discordButton.clicked() }
                }
                Label {
                    visible: {
                        if (!query.length) return false
                        for (var i=0; i<cards.children.length; ++i) {
                            var child=cards.children[i]
                            if ((child instanceof SettingSwitch || child instanceof SettingChoice) && child.visible) return false
                        }
                        return true
                    }
                    text: qsTr("No matching settings")
                }
            }
        }
    }
    Window.onActiveFocusItemChanged: {
        var item = Window.activeFocusItem
        if (!item) return
        var ancestor = item
        while (ancestor && ancestor !== cards) ancestor = ancestor.parent
        if (!ancestor) return
        var top = item.mapToItem(list.contentItem, 0, 0).y
        if (top < list.contentY) list.contentY = Math.max(0, top - 8)
        else if (top + item.height > list.contentY + list.height)
            list.contentY = Math.max(0, Math.min(list.contentHeight-list.height, top+item.height-list.height+8))
    }
}
