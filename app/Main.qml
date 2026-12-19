import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root
    required property var controller
    required property var catalog
    required property var animator
    required property var editor
    required property var gradient   // GradientEditor: the gradient tab's stops, angle and own preview
    property int initialIndex: 0
    property bool startPerKey: false
    property bool startGradient: false
    property bool startAbout: false
    // Start values: the last settings this app applied (the keyboard cannot be read back).
    property bool restored: false
    property color initialEffectColor: "#00ff00"
    property bool initialRainbow: false
    property int initialSpeedValue: 2
    property int initialBrightness: 3

    // Three colours, each with its own purpose; the single picker edits whichever is active.
    property color effectColor: initialEffectColor   // whole-keyboard effects
    property color brushColor: "#ff0000"    // per key: what a click paints
    property color baseColor: "#0000ff"     // per key: the solid colour "Fill all" lays down
    property bool editingBase: false
    property int selectedStop: 0                // gradient tab: which marker the picker edits
    // A function, not a binding: the change handlers below run at the moment a target changes, and a
    // binding may not have been re-evaluated yet by then (it would hand the picker the OLD colour).
    function stopColor(i) {
        const stops = gradient.stops
        return (i >= 0 && i < stops.length) ? stops[i].color : "#ffffff"
    }
    function activeColor() {
        if (gradientTab) return stopColor(selectedStop)
        return perKey ? (editingBase ? baseColor : brushColor) : effectColor
    }
    function setActiveColor(c) {
        if (gradientTab) gradient.setStopColor(selectedStop, c)
        else if (perKey) { if (editingBase) baseColor = c; else brushColor = c }
        else effectColor = c
    }
    function editGradientKeys() {
        root.editor.copyFrom(root.gradient.result)
        modeTabs.currentIndex = 1
    }
    onPerKeyChanged: picker.setColor(activeColor())
    onGradientTabChanged: picker.setColor(activeColor())
    onEditingBaseChanged: picker.setColor(activeColor())
    onSelectedStopChanged: picker.setColor(activeColor())

    width: 980
    height: 900
    minimumWidth: 780
    minimumHeight: 780
    visible: true
    title: "ColorCherryPick"

    readonly property var brightnessNames: [qsTr("Off"), qsTr("Low"), qsTr("Medium"),
                                            qsTr("High"), qsTr("Full")]
    readonly property var speedNames: [qsTr("Very slow"), qsTr("Slow"), qsTr("Medium"),
                                       qsTr("Fast"), qsTr("Very fast")]
    readonly property var info: catalog.modes[modeBox.currentIndex]
    // Whole keyboard (one effect for all keys) is the default tab; per key and gradient are the others.
    readonly property bool effectsTab: modeTabs.currentIndex === 0
    readonly property bool perKey: modeTabs.currentIndex === 1
    readonly property bool gradientTab: modeTabs.currentIndex === 2
    readonly property bool showColor: info.usesColor && !(info.supportsRainbow && rainbowSwitch.checked)
    // The slider reads left (slow) to right (fast); the firmware value counts the other way.
    readonly property int firmwareSpeed: info.supportsSpeed ? 4 - speedSlider.value : 2

    // Keep the preview in step with the controls, and pause it when nobody can see it
    // (or when the per-key editor, which has nothing to animate, is showing).
    Binding { target: root.animator; property: "mode"; value: root.info.mode }
    Binding { target: root.animator; property: "color"; value: root.effectColor }
    Binding { target: root.animator; property: "rainbow"
              value: root.info.supportsRainbow && rainbowSwitch.checked }
    Binding { target: root.animator; property: "speed"; value: root.firmwareSpeed }
    Binding { target: root.animator; property: "brightness"; value: brightness.value }
    Binding { target: root.animator; property: "running"
              value: root.visible && root.visibility !== Window.Minimized && root.effectsTab }
    Binding { target: root.gradient.result; property: "brightness"; value: brightness.value }
    Binding { target: root.editor; property: "brightness"; value: brightness.value }

    // ---- proportions -----------------------------------------------------------------------------------------
    // One scale for every gap: 5, 8, 13, 21, 34, 55 (each the sum of the two before it, ratio ~ 1:1.618), multiplied by the
    // font height so it follows the user's font. Small gaps join things that belong together (a label and its control),
    // big gaps separate groups. The picker and controls columns stand in the same ratio. The window itself and the control
    // heights are NOT golden: the keyboard decides the width, Breeze and the font decide the heights.
    FontMetrics { id: fontMetrics }
    function sp(n) { return Math.round(n * fontMetrics.height / 18) }
    readonly property int s1: sp(5)
    readonly property int s2: sp(8)
    readonly property int s3: sp(13)
    readonly property int s4: sp(21)
    readonly property int s5: sp(34)
    readonly property int s6: sp(55)
    readonly property int labelWidth: sp(89)
    readonly property real phi: 1.618

    // Colours come from the palette. The warning colour is chosen by how light the window is, so it stays readable on a
    // light and on a dark theme.
    readonly property color warningColor: palette.window.hsvValue > 0.5 ? "#a64d00" : "#e67e22"
    readonly property color outlineColor: Qt.alpha(palette.windowText, 0.5)

    component Hint: Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: root.palette.placeholderText
    }

    Shortcut { sequence: "Ctrl+1"; onActivated: modeTabs.currentIndex = 0 }
    Shortcut { sequence: "Ctrl+2"; onActivated: modeTabs.currentIndex = 1 }
    Shortcut { sequence: "Ctrl+3"; onActivated: modeTabs.currentIndex = 2 }
    Shortcut { sequence: StandardKey.HelpContents; onActivated: aboutDialog.open() }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: root.s5
        spacing: root.s4

        // Disconnected / error banner
        Frame {
            Layout.fillWidth: true
            visible: root.controller.problem && !root.controller.busy
            background: Rectangle {
                radius: 6
                color: Qt.alpha(root.warningColor, 0.18)
                border.color: root.warningColor
            }
            RowLayout {
                anchors.fill: parent
                spacing: root.s3
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: root.controller.errorText.length > 0
                          ? root.controller.errorText : qsTr("Keyboard not connected")
                }
                Button {
                    visible: !root.controller.connected
                    text: qsTr("Reconnect")
                    onClicked: root.controller.reconnect()
                }
                Button {
                    visible: root.controller.canRetry
                    text: qsTr("Retry")
                    onClicked: root.controller.retry()
                }
                // A ready-made text for a new issue (model, what was tried, what went wrong, system version): no report contents.
                Button {
                    objectName: "copyReportButton"
                    text: qsTr("Copy report")
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Copies a text you can paste into a new issue: the model, what you tried, what went wrong. It contains no keystrokes, no paths from your home folder and no names.")
                    onClicked: root.controller.copyIssueReport()
                }
                // The keyboard answered, but not with the exact reply that is expected: a risky way out, asked about first.
                Button {
                    objectName: "looseButton"
                    visible: root.controller.canTryLoose
                    text: qsTr("Loose checking…")
                    onClicked: looseDialog.open()
                }
            }
        }

        // The keyboard: what every tab below shows and changes.
        KeyboardPreview {
            objectName: "preview"
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredHeight: implicitHeight
            keys: root.animator.keys
            colors: root.gradientTab ? root.gradient.result.colors
                                     : (root.perKey ? root.editor.colors : root.animator.colors)
            unitsWide: root.animator.width
            unitsHigh: root.animator.height
            offsetX: root.animator.offsetX
            offsetY: root.animator.offsetY
            visibleKeys: root.animator.visibleKeys
            onKeyPressed: (index, button) => {
                // Left click paints with the brush, right click with the base colour (an eraser
                // back to the base). In the effects tab any click is a simulated key press.
                if (root.gradientTab) return   // the gradient is not painted by hand
                if (root.perKey)
                    root.editor.paint(index, button === Qt.RightButton ? root.baseColor : root.brushColor)
                else root.animator.press(index)
            }
        }

        // Real tabs, joined to the panel they switch: the three modes are exclusive pages of one control area.
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            TabBar {
                id: modeTabs
                objectName: "modeTabs"
                Layout.alignment: Qt.AlignLeft
                currentIndex: root.startGradient ? 2 : (root.startPerKey ? 1 : 0)
                TabButton { text: qsTr("Whole keyboard") }
                TabButton { text: qsTr("Per key") }
                TabButton { objectName: "gradientTabButton"; text: qsTr("Gradient") }
            }

            Frame {
                Layout.fillWidth: true
                Layout.fillHeight: true
                padding: root.s4

                ColumnLayout {
                    anchors.fill: parent
                    spacing: root.s3

                    Hint {
                        text: root.gradientTab
                              ? qsTr("Drag the markers to move the colours, click one to edit its colour. Nothing is sent until you press Apply.")
                              : root.perKey
                                ? qsTr("Click keys to paint them with the brush colour. Nothing is sent until you press Apply.")
                                : qsTr("Preview: an approximation of the effect. Nothing is sent until you press Apply.")
                    }
                    Hint {
                        visible: root.effectsTab && root.info.reactive
                        font.italic: true
                        text: qsTr("This effect reacts to key presses. The preview presses G for you; click keys to try your own.")
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: root.s5

                        // Left: the colour. The header slot has the same height in every mode, so the picker below it
                        // always starts at the same place.
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.alignment: Qt.AlignTop
                            spacing: root.s3

                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.max(root.s6, gradientBarItem.implicitHeight)

                                // whole keyboard: which colour this is
                                RowLayout {
                                    visible: root.effectsTab
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width
                                    spacing: root.s2
                                    Rectangle {
                                        width: root.s4; height: root.s4; radius: 4
                                        color: root.effectColor
                                        border.color: root.outlineColor; border.width: 1
                                    }
                                    Label { text: qsTr("Colour"); Layout.fillWidth: true }
                                }

                                // per key: two colours, the picker edits the selected one
                                RowLayout {
                                    visible: root.perKey
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width
                                    spacing: root.s2
                                    ButtonGroup { id: colourTarget }
                                    Button {
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        checkable: true
                                        checked: !root.editingBase
                                        ButtonGroup.group: colourTarget
                                        onClicked: root.editingBase = false
                                        contentItem: RowLayout {
                                            spacing: root.s2
                                            Rectangle { width: root.s4; height: root.s4; radius: 4; color: root.brushColor
                                                        border.color: root.outlineColor; border.width: 1 }
                                            Label { text: qsTr("Brush"); Layout.fillWidth: true }
                                        }
                                    }
                                    Button {
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        checkable: true
                                        checked: root.editingBase
                                        ButtonGroup.group: colourTarget
                                        onClicked: root.editingBase = true
                                        contentItem: RowLayout {
                                            spacing: root.s2
                                            Rectangle { width: root.s4; height: root.s4; radius: 4; color: root.baseColor
                                                        border.color: root.outlineColor; border.width: 1 }
                                            Label { text: qsTr("Base"); Layout.fillWidth: true }
                                        }
                                    }
                                }

                                // gradient: the bar with its draggable markers; the picker edits the selected marker
                                GradientBar {
                                    id: gradientBarItem
                                    objectName: "gradientBarItem"
                                    visible: root.gradientTab
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width
                                    gradient: root.gradient
                                    selectedStop: root.selectedStop
                                    onStopSelected: (index) => root.selectedStop = index
                                }
                            }

                            // The picker keeps its place and size when a mode has no colour to pick: it is dimmed and says why.
                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: picker.implicitHeight
                                ColorPicker {
                                    id: picker
                                    objectName: "picker"
                                    anchors.fill: parent
                                    enabled: root.perKey || root.gradientTab || (root.effectsTab && root.showColor)
                                    opacity: enabled ? 1.0 : 0.35
                                    caption: root.gradientTab
                                             ? qsTr("Colour %1 of %2").arg(root.selectedStop + 1).arg(root.gradient.stops.length)
                                             : ""
                                    Component.onCompleted: setColor(root.activeColor())
                                    onValueChanged: root.setActiveColor(value)
                                }
                                Label {
                                    anchors.centerIn: parent
                                    width: parent.width - 2 * root.s4
                                    visible: !picker.enabled
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.WordWrap
                                    text: root.info.usesColor
                                          ? qsTr("The rainbow uses the keyboard's own colours.")
                                          : qsTr("This effect has no colour setting.")
                                }
                            }
                        }

                        // Right: effect parameters, or the per-key tools. Labels share one column so every control lines up.
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.preferredWidth: root.phi
                            Layout.alignment: Qt.AlignTop
                            Layout.fillHeight: true
                            spacing: root.s3

                            // --- whole keyboard ---
                            RowLayout {
                                visible: root.effectsTab
                                Layout.fillWidth: true
                                spacing: root.s3
                                Label { text: qsTr("Effect"); Layout.preferredWidth: root.labelWidth; horizontalAlignment: Text.AlignRight }
                                ComboBox {
                                    id: modeBox
                                    objectName: "modeBox"
                                    Layout.fillWidth: true
                                    model: root.catalog.modes
                                    textRole: "name"
                                    currentIndex: root.initialIndex
                                }
                            }
                            Hint {
                                visible: root.effectsTab
                                text: root.info.description
                            }
                            Switch {
                                id: rainbowSwitch
                                objectName: "rainbowSwitch"
                                Layout.leftMargin: root.labelWidth + root.s3
                                checked: root.initialRainbow
                                visible: root.effectsTab && root.info.supportsRainbow
                                text: qsTr("Rainbow colours")
                            }
                            RowLayout {
                                visible: root.effectsTab && root.info.supportsSpeed
                                Layout.fillWidth: true
                                spacing: root.s3
                                Label { text: qsTr("Speed"); Layout.preferredWidth: root.labelWidth; horizontalAlignment: Text.AlignRight }
                                Slider {
                                    id: speedSlider
                                    objectName: "speedSlider"
                                    Layout.fillWidth: true
                                    from: 0; to: 4; stepSize: 1; snapMode: Slider.SnapAlways
                                    value: root.initialSpeedValue
                                }
                                Label { text: root.speedNames[speedSlider.value]; Layout.preferredWidth: root.labelWidth }
                            }

                            // --- gradient ---
                            RowLayout {
                                visible: root.gradientTab
                                Layout.fillWidth: true
                                spacing: root.s2
                                Button {
                                    objectName: "addStop"
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    text: qsTr("Add colour")
                                    enabled: root.gradient.canAdd
                                    onClicked: {
                                        const i = root.gradient.addStop()
                                        if (i >= 0) { root.selectedStop = i; picker.setColor(root.activeColor()) }
                                    }
                                }
                                Button {
                                    objectName: "removeStop"
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    text: qsTr("Remove colour")
                                    enabled: root.gradient.canRemove
                                    onClicked: {
                                        root.gradient.removeStop(root.selectedStop)
                                        root.selectedStop = Math.min(root.selectedStop, root.gradient.stops.length - 1)
                                        picker.setColor(root.activeColor())
                                    }
                                }
                            }
                            RowLayout {
                                visible: root.gradientTab
                                Layout.fillWidth: true
                                spacing: root.s3
                                Label { text: qsTr("Angle"); Layout.preferredWidth: root.labelWidth; horizontalAlignment: Text.AlignRight }
                                Slider {
                                    objectName: "angleSlider"
                                    Layout.fillWidth: true
                                    from: 0; to: 360; stepSize: 5; snapMode: Slider.SnapAlways
                                    value: root.gradient.angle
                                    onMoved: root.gradient.angle = value
                                }
                                Label { text: qsTr("%1°").arg(Math.round(root.gradient.angle)); Layout.preferredWidth: root.labelWidth }
                            }
                            Hint {
                                visible: root.gradientTab
                                text: qsTr("0° runs left to right, 90° top to bottom. Up to six colours. Put two markers on the same spot for a hard edge.")
                            }
                            Button {
                                objectName: "editKeys"
                                visible: root.gradientTab
                                Layout.fillWidth: true
                                text: qsTr("Edit these keys on the Per key tab")
                                // Replacing keys the user painted by hand is asked first: there is no undo.
                                onClicked: root.editor.hasPaint ? replaceDialog.open() : root.editGradientKeys()
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: root.gradientTab && !root.gradient.result.canApply
                                wrapMode: Text.WordWrap
                                color: root.warningColor
                                text: root.gradient.result.applyBlockedReason
                            }

                            // --- per key ---
                            GridLayout {
                                visible: root.perKey
                                Layout.fillWidth: true
                                columns: 2
                                rowSpacing: root.s2
                                columnSpacing: root.s2
                                uniformCellWidths: true
                                Button {
                                    objectName: "fillBase"
                                    Layout.fillWidth: true
                                    text: qsTr("Fill all with base")
                                    onClicked: root.editor.fill(root.baseColor)
                                }
                                Button {
                                    Layout.fillWidth: true
                                    text: qsTr("Clear all keys")
                                    onClicked: root.editor.clear()
                                }
                                Button {
                                    Layout.fillWidth: true
                                    text: qsTr("Paint W A S D")
                                    onClicked: root.editor.paintWasd(root.brushColor)
                                }
                                Button {
                                    Layout.fillWidth: true
                                    text: qsTr("Paint arrow keys")
                                    onClicked: root.editor.paintArrows(root.brushColor)
                                }
                            }
                            Hint {
                                visible: root.perKey
                                text: qsTr("Game mode: fill everything with the base colour, then paint W A S D with the brush. Left-click paints a key with the brush, right-click puts it back to the base colour.")
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: root.perKey && !root.editor.canApply
                                wrapMode: Text.WordWrap
                                color: root.warningColor
                                text: root.editor.applyBlockedReason
                            }
                            Hint {
                                visible: root.perKey
                                text: qsTr("Apply writes the keyboard's memory once. Keys you leave off stay dark.")
                            }

                            Item { Layout.fillHeight: true }

                            // --- all modes: brightness sits at the bottom of the column, level with the Hex row ---
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: root.s3
                                Label { text: qsTr("Brightness"); Layout.preferredWidth: root.labelWidth; horizontalAlignment: Text.AlignRight }
                                Slider {
                                    id: brightness
                                    objectName: "brightnessSlider"
                                    Layout.fillWidth: true
                                    from: 0; to: 4; stepSize: 1; snapMode: Slider.SnapAlways
                                    value: root.initialBrightness
                                }
                                Label { text: root.brightnessNames[brightness.value]; Layout.preferredWidth: root.labelWidth }
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: root.s3
            ToolButton {
                objectName: "aboutButton"
                text: qsTr("About")
                icon.name: "help-about"
                onClicked: aboutDialog.open()
            }
            // Several keyboards connected: choose which one to control. With one keyboard this does not appear.
            ComboBox {
                id: deviceBox
                objectName: "deviceBox"
                visible: root.controller.devices.length > 1
                enabled: !root.controller.busy
                model: root.controller.devices
                textRole: "label"
                Accessible.name: qsTr("Keyboard")
                // The chosen port, or the first keyboard until the user chooses.
                currentIndex: {
                    const list = root.controller.devices
                    for (let i = 0; i < list.length; ++i)
                        if (list[i].port === root.controller.selectedPort) return i
                    return 0
                }
                onActivated: (index) => root.controller.selectDevice(root.controller.devices[index].port)
            }
            ColumnLayout {
                spacing: 2
                Label {
                    objectName: "deviceLabel"
                    visible: root.controller.deviceName.length > 0
                    text: root.controller.deviceName + " \u00b7 " + root.controller.deviceStatus
                          + (root.controller.deviceNote.length > 0 && root.controller.deviceStatus !== "verified"
                             ? " \u2014 " + root.controller.deviceNote : "")
                    color: root.controller.deviceStatus === "verified" ? root.palette.placeholderText : root.warningColor
                    elide: Text.ElideRight
                    Layout.maximumWidth: root.sp(560)
                }
                RowLayout {
                    visible: root.controller.looseEcho
                    spacing: root.s2
                    Label {
                        objectName: "looseNote"
                        text: qsTr("Loose checking is on: the app cannot tell whether the keyboard understood a packet.")
                        color: root.warningColor
                    }
                    Button {
                        objectName: "strictAgainButton"
                        flat: true
                        text: qsTr("Strict again")
                        onClicked: root.controller.disableLooseEcho()
                    }
                }
                Label {
                    visible: root.restored
                    text: qsTr("Showing what this app last sent. The keyboard cannot be read back.")
                    font.italic: true
                    color: root.palette.placeholderText
                }
            }
            Item { Layout.fillWidth: true }
            // Busy cue next to the button it belongs to.
            BusyIndicator {
                implicitWidth: root.s5
                implicitHeight: root.s5
                running: root.controller.busy
                visible: running
            }
            Button {
                objectName: "applyButton"
                text: qsTr("Apply to keyboard")
                highlighted: true
                enabled: !root.controller.busy
                         && (root.gradientTab ? root.gradient.result.canApply : (!root.perKey || root.editor.canApply))
                onClicked: {
                    // Per-key colours go out as one frame, never as a whole-keyboard effect:
                    // that would light every key with the brush colour.
                    if (root.gradientTab) {
                        root.controller.applyPerKey(root.gradient.result)
                        return
                    }
                    if (root.perKey) {
                        root.controller.applyPerKey(root.editor)
                        return
                    }
                    root.controller.applyEffect(
                        root.info.mode, root.effectColor,
                        root.info.supportsRainbow && rainbowSwitch.checked,
                        root.firmwareSpeed, brightness.value)
                }
            }
        }
    }

    // About: version, licence, thanks, author, and how to use the program.
    Dialog {
        id: aboutDialog
        Component.onCompleted: if (root.startAbout) open()
        objectName: "aboutDialog"
        title: qsTr("About ColorCherryPick")
        modal: true
        anchors.centerIn: parent
        width: Math.min(root.width - 2 * root.s5, root.sp(560))
        height: Math.min(root.height - 2 * root.s5, root.sp(600))
        standardButtons: Dialog.Close
        padding: root.s4
        contentItem: ScrollView {
            id: aboutScroll
            clip: true
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ColumnLayout {
                width: aboutScroll.availableWidth
                spacing: root.s3

                Label {
                    objectName: "aboutVersion"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    font.pointSize: Qt.application.font.pointSize * 1.3
                    font.bold: true
                    text: qsTr("ColorCherryPick %1").arg(Qt.application.version)
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: qsTr("Set the RGB lighting of your Cherry keyboard on GNU/Linux. Not affiliated with Cherry.")
                }

                Label { text: qsTr("How to use"); font.bold: true; Layout.topMargin: root.s2 }
                Hint {
                    color: root.palette.windowText
                    text: qsTr("Whole keyboard: pick one effect for every key, then its colour, speed and brightness. The preview is an approximation of what the keyboard does.")
                }
                Hint {
                    color: root.palette.windowText
                    text: qsTr("Per key: choose a Brush and a Base colour. Click a key to paint it with the Brush; right-click puts it back to the Base colour. Keys you leave off stay dark.")
                }
                Hint {
                    color: root.palette.windowText
                    text: qsTr("Gradient: place up to six colours on the bar and set the angle. \"Edit these keys\" moves the result to the Per key tab for fine-tuning.")
                }
                Hint {
                    color: root.palette.windowText
                    text: qsTr("Nothing is sent while you experiment. \"Apply to keyboard\" sends what the current tab shows, once. The keyboard keeps it, also after you close this program or unplug the keyboard. The keyboard cannot be read back, so after a restart the app shows what it last sent.")
                }

                Label { text: qsTr("Licence"); font.bold: true; Layout.topMargin: root.s2 }
                Hint {
                    color: root.palette.windowText
                    text: qsTr("MIT licence: free to use, copy and change, without warranty. The full text is in the LICENSE file.")
                }

                Label { text: qsTr("Thanks"); font.bold: true; Layout.topMargin: root.s2 }
                Hint {
                    color: root.palette.windowText
                    textFormat: Text.RichText
                    text: qsTr("Built on the protocol documentation and the list of compatible keyboards of <a href=\"https://github.com/skraus-dev/cherryrgb-rs\">cherryrgb-rs</a> (MIT) by Sebastian Kraus.")
                    onLinkActivated: (link) => Qt.openUrlExternally(link)
                }

                Label { text: qsTr("Something not working?"); font.bold: true; Layout.topMargin: root.s2 }
                Hint {
                    color: root.palette.windowText
                    text: qsTr("Copy a ready-made report and paste it into a new issue. It holds the keyboard model, what you last tried, what went wrong and the system version, and nothing from your keystrokes, no paths from your home folder and no names.")
                }
                Button {
                    objectName: "aboutCopyReportButton"
                    text: qsTr("Copy report for an issue")
                    onClicked: root.controller.copyIssueReport()
                }

                Label { text: qsTr("Author"); font.bold: true; Layout.topMargin: root.s2 }
                Hint {
                    color: root.palette.windowText
                    text: qsTr("Daan Riegman (switchboy)")
                }
            }
        }
    }

    Dialog {
        id: replaceDialog
        objectName: "replaceDialog"
        title: qsTr("Replace the keys you painted?")
        modal: true
        anchors.centerIn: parent
        width: Math.min(root.width - 40, 420)
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: root.editGradientKeys()
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("The Per key tab already holds keys you painted. Editing the gradient's keys there replaces them, and this cannot be undone.")
        }
    }

    // The risky way out when a keyboard answers differently from what is expected: always asked first.
    Dialog {
        id: looseDialog
        objectName: "looseDialog"
        title: qsTr("Accept looser answers from the keyboard?")
        modal: true
        closePolicy: Popup.NoAutoClose
        anchors.centerIn: parent
        width: Math.min(root.width - 40, 480)
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: root.controller.enableLooseEcho()
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("The keyboard answered, but not with the exact reply this app expects. That can mean a model with small "
                       + "differences in its protocol. With loose checking the app sends the same packets as before but accepts "
                       + "any answer to the right command, so it can no longer tell whether the keyboard understood them. "
                       + "Only continue if you accept that risk. It lasts until you close the app and applies to this keyboard "
                       + "model only.")
        }
    }

    // The first per-key picture on a model nobody has verified asks once (docs/history/MULTI-MODEL-PROPOSAL.md).
    Dialog {
        id: unverifiedDialog
        objectName: "unverifiedDialog"
        property string modelName: ""
        title: qsTr("This model has not been verified")
        modal: true
        closePolicy: Popup.NoAutoClose   // only Yes or No answers it; Escape must not drop the picture silently
        anchors.centerIn: parent
        width: Math.min(root.width - 40, 460)
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: root.controller.confirmUnverified()
        onRejected: root.controller.declineUnverified()
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("%1 uses the same protocol as keyboards that have been tested, but nobody has confirmed per-key colours on it yet. "
                       + "The app only sends the standard lighting commands and never touches firmware. Send this picture anyway? "
                       + "You will not be asked again for this model.").arg(unverifiedDialog.modelName)
        }
    }
    Connections {
        target: root.controller
        function onConfirmationNeeded(modelName) {
            unverifiedDialog.modelName = modelName
            unverifiedDialog.open()
        }
        // The keyboard went away or changed: the question no longer applies.
        function onConfirmationCancelled() { unverifiedDialog.close() }
    }
}
