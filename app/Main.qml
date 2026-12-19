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
    height: 880
    minimumWidth: 780
    minimumHeight: 760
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

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 14

        // Disconnected / error banner
        Frame {
            Layout.fillWidth: true
            visible: root.controller.problem && !root.controller.busy
            background: Rectangle {
                radius: 6
                color: Qt.alpha("#e67e22", 0.18)
                border.color: "#e67e22"
            }
            RowLayout {
                anchors.fill: parent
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
            }
        }

        TabBar {
            id: modeTabs
            objectName: "modeTabs"
            Layout.alignment: Qt.AlignHCenter
            currentIndex: root.startGradient ? 2 : (root.startPerKey ? 1 : 0)
            TabButton { text: qsTr("Whole keyboard") }
            TabButton { text: qsTr("Per key") }
            TabButton { objectName: "gradientTabButton"; text: qsTr("Gradient") }
        }

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: root.gradientTab
                  ? qsTr("Drag the markers to move the colours, click one to edit its colour. Nothing is sent until you press Apply.")
                  : root.perKey
                    ? qsTr("Click keys to paint them with the brush colour. Nothing is sent until you press Apply.")
                    : qsTr("Preview: an approximation of the effect. Nothing is sent until you press Apply.")
            opacity: 0.7
        }

        KeyboardPreview {
            objectName: "preview"
            Layout.fillWidth: true
            Layout.maximumWidth: 900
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

        Label {
            Layout.alignment: Qt.AlignHCenter
            visible: root.effectsTab && root.info.reactive
            text: qsTr("This effect reacts to key presses. The preview presses G for you; click keys to try your own.")
            font.italic: true
            opacity: 0.8
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 32

            // Left: colour (the effect colour, or the brush in per-key mode)
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                spacing: 10

                // Gradient: the bar with its draggable markers; the picker edits the selected marker.
                GradientBar {
                    objectName: "gradientBarItem"
                    visible: root.gradientTab
                    Layout.fillWidth: true
                    gradient: root.gradient
                    selectedStop: root.selectedStop
                    onStopSelected: (index) => root.selectedStop = index
                }
                Label {
                    visible: root.gradientTab
                    text: qsTr("Colour %1 of %2").arg(root.selectedStop + 1).arg(root.gradient.stops.length)
                    opacity: 0.8
                }

                // Per key: two colours, the picker edits the selected one.
                RowLayout {
                    visible: root.perKey
                    Layout.fillWidth: true
                    spacing: 8
                    ButtonGroup { id: colourTarget }
                    Button {
                        Layout.fillWidth: true
                        checkable: true
                        checked: !root.editingBase
                        ButtonGroup.group: colourTarget
                        onClicked: root.editingBase = false
                        contentItem: RowLayout {
                            spacing: 8
                            Rectangle { width: 22; height: 22; radius: 4; color: root.brushColor
                                        border.color: "#80ffffff"; border.width: 1 }
                            Label { text: qsTr("Brush"); Layout.fillWidth: true }
                        }
                    }
                    Button {
                        Layout.fillWidth: true
                        checkable: true
                        checked: root.editingBase
                        ButtonGroup.group: colourTarget
                        onClicked: root.editingBase = true
                        contentItem: RowLayout {
                            spacing: 8
                            Rectangle { width: 22; height: 22; radius: 4; color: root.baseColor
                                        border.color: "#80ffffff"; border.width: 1 }
                            Label { text: qsTr("Base"); Layout.fillWidth: true }
                        }
                    }
                }
                ColorPicker {
                    id: picker
                    objectName: "picker"
                    Layout.fillWidth: true
                    visible: root.perKey || root.gradientTab || (root.effectsTab && root.showColor)
                    Component.onCompleted: setColor(root.activeColor())
                    onValueChanged: root.setActiveColor(value)
                }
                Label {
                    Layout.fillWidth: true
                    visible: root.effectsTab && !root.showColor
                    wrapMode: Text.WordWrap
                    opacity: 0.7
                    text: root.info.usesColor
                          ? qsTr("The rainbow uses the keyboard's own colours.")
                          : qsTr("This effect has no colour setting.")
                }
            }

            // Right: effect parameters, or the per-key tools
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                spacing: 10

                // --- whole keyboard ---
                Label { visible: root.effectsTab; text: qsTr("Effect") }
                ComboBox {
                    id: modeBox
                    objectName: "modeBox"
                    visible: root.effectsTab
                    Layout.fillWidth: true
                    model: root.catalog.modes
                    textRole: "name"
                    currentIndex: root.initialIndex
                }
                Label {
                    Layout.fillWidth: true
                    visible: root.effectsTab
                    wrapMode: Text.WordWrap
                    opacity: 0.75
                    text: root.info.description
                }
                Switch {
                    id: rainbowSwitch
                    objectName: "rainbowSwitch"
                    checked: root.initialRainbow
                    visible: root.effectsTab && root.info.supportsRainbow
                    text: qsTr("Rainbow colours")
                }
                Label {
                    visible: root.effectsTab && root.info.supportsSpeed
                    text: qsTr("Speed: %1").arg(root.speedNames[speedSlider.value])
                }
                Slider {
                    id: speedSlider
                    objectName: "speedSlider"
                    visible: root.effectsTab && root.info.supportsSpeed
                    Layout.fillWidth: true
                    from: 0; to: 4; stepSize: 1; snapMode: Slider.SnapAlways
                    value: root.initialSpeedValue
                }

                // --- gradient ---
                RowLayout {
                    visible: root.gradientTab
                    Layout.fillWidth: true
                    spacing: 8
                    Button {
                        objectName: "addStop"
                        Layout.fillWidth: true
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
                        text: qsTr("Remove colour")
                        enabled: root.gradient.canRemove
                        onClicked: {
                            root.gradient.removeStop(root.selectedStop)
                            root.selectedStop = Math.min(root.selectedStop, root.gradient.stops.length - 1)
                            picker.setColor(root.activeColor())
                        }
                    }
                }
                Label { visible: root.gradientTab; text: qsTr("Angle: %1°").arg(Math.round(root.gradient.angle)) }
                Slider {
                    objectName: "angleSlider"
                    visible: root.gradientTab
                    Layout.fillWidth: true
                    from: 0; to: 360; stepSize: 5; snapMode: Slider.SnapAlways
                    value: root.gradient.angle
                    onMoved: root.gradient.angle = value
                }
                Label {
                    Layout.fillWidth: true
                    visible: root.gradientTab
                    wrapMode: Text.WordWrap
                    opacity: 0.75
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
                    color: "#e67e22"
                    text: root.gradient.result.applyBlockedReason
                }

                // --- per key ---
                GridLayout {
                    visible: root.perKey
                    Layout.fillWidth: true
                    columns: 2
                    rowSpacing: 8
                    columnSpacing: 8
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
                Label {
                    Layout.fillWidth: true
                    visible: root.perKey
                    wrapMode: Text.WordWrap
                    opacity: 0.75
                    text: qsTr("Game mode: fill everything with the base colour, then paint W A S D with the brush. Left-click paints a key with the brush, right-click puts it back to the base colour.")
                }
                Label {
                    Layout.fillWidth: true
                    visible: root.perKey && !root.editor.canApply
                    wrapMode: Text.WordWrap
                    color: "#e67e22"
                    text: root.editor.applyBlockedReason
                }
                Label {
                    Layout.fillWidth: true
                    visible: root.perKey
                    wrapMode: Text.WordWrap
                    opacity: 0.6
                    text: qsTr("Apply writes the keyboard's memory once. Keys you leave off stay dark.")
                }

                // --- both ---
                Label { text: qsTr("Brightness: %1").arg(root.brightnessNames[brightness.value]) }
                Slider {
                    id: brightness
                    objectName: "brightnessSlider"
                    Layout.fillWidth: true
                    from: 0; to: 4; stepSize: 1; snapMode: Slider.SnapAlways
                    value: root.initialBrightness
                }
                Item { Layout.fillHeight: true }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                spacing: 2
                Label {
                    objectName: "deviceLabel"
                    visible: root.controller.deviceName.length > 0
                    text: root.controller.deviceName + " \u00b7 " + root.controller.deviceStatus
                          + (root.controller.deviceNote.length > 0 && root.controller.deviceStatus !== "verified"
                             ? " \u2014 " + root.controller.deviceNote : "")
                    color: root.controller.deviceStatus === "verified" ? root.palette.text : "#e67e22"
                    opacity: root.controller.deviceStatus === "verified" ? 0.6 : 1.0
                    elide: Text.ElideRight
                    Layout.maximumWidth: 560
                }
                Label {
                    visible: root.restored
                    text: qsTr("Showing what this app last sent. The keyboard cannot be read back.")
                    font.italic: true
                    opacity: 0.6
                }
            }
            Item { Layout.fillWidth: true }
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

    // Busy cue in the top right corner while the keyboard is being written.
    BusyIndicator {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 8
        width: 32
        height: 32
        running: root.controller.busy
        visible: running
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

    // The first per-key picture on a model nobody has verified asks once (docs/MULTI-MODEL-PROPOSAL.md).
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
