import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root
    required property var controller
    required property var catalog
    required property var animator
    property int initialIndex: 0

    width: 860
    height: 800
    minimumWidth: 700
    minimumHeight: 720
    visible: true
    title: "ColorCherryPick"

    readonly property var brightnessNames: [qsTr("Off"), qsTr("Low"), qsTr("Medium"),
                                            qsTr("High"), qsTr("Full")]
    readonly property var speedNames: [qsTr("Very slow"), qsTr("Slow"), qsTr("Medium"),
                                       qsTr("Fast"), qsTr("Very fast")]
    readonly property var info: catalog.modes[modeBox.currentIndex]
    readonly property bool showColor: info.usesColor && !(info.supportsRainbow && rainbowSwitch.checked)
    // The slider reads left (slow) to right (fast); the firmware value counts the other way.
    readonly property int firmwareSpeed: info.supportsSpeed ? 4 - speedSlider.value : 2

    // Keep the preview in step with the controls, and pause it when nobody can see it.
    Binding { target: root.animator; property: "mode"; value: root.info.mode }
    Binding { target: root.animator; property: "color"; value: picker.value }
    Binding { target: root.animator; property: "rainbow"
              value: root.info.supportsRainbow && rainbowSwitch.checked }
    Binding { target: root.animator; property: "speed"; value: root.firmwareSpeed }
    Binding { target: root.animator; property: "brightness"; value: brightness.value }
    Binding { target: root.animator; property: "running"
              value: root.visible && root.visibility !== Window.Minimized }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 14

        // Disconnected / permission banner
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

        Label {
            text: qsTr("Preview: an approximation of the effect. Nothing is sent until you press Apply.")
            opacity: 0.7
        }

        KeyboardPreview {
            Layout.fillWidth: true
            Layout.maximumWidth: 640
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredHeight: implicitHeight
            animator: root.animator
        }

        Label {
            Layout.alignment: Qt.AlignHCenter
            visible: root.info.reactive
            text: qsTr("This effect reacts to key presses. The preview presses G for you; click keys to try your own.")
            font.italic: true
            opacity: 0.8
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 32

            // Left: colour
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                spacing: 10

                ColorPicker {
                    id: picker
                    Layout.fillWidth: true
                    visible: root.showColor
                }
                Label {
                    Layout.fillWidth: true
                    visible: !root.showColor
                    wrapMode: Text.WordWrap
                    opacity: 0.7
                    text: root.info.usesColor
                          ? qsTr("The rainbow uses the keyboard's own colours.")
                          : qsTr("This effect has no colour setting.")
                }
            }

            // Right: mode and parameters
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                spacing: 10

                Label { text: qsTr("Effect") }
                ComboBox {
                    id: modeBox
                    Layout.fillWidth: true
                    model: root.catalog.modes
                    textRole: "name"
                    currentIndex: root.initialIndex
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    opacity: 0.75
                    text: root.info.description
                }

                Switch {
                    id: rainbowSwitch
                    visible: root.info.supportsRainbow
                    text: qsTr("Rainbow colours")
                }

                Label {
                    visible: root.info.supportsSpeed
                    text: qsTr("Speed: %1").arg(root.speedNames[speedSlider.value])
                }
                Slider {
                    id: speedSlider
                    visible: root.info.supportsSpeed
                    Layout.fillWidth: true
                    from: 0; to: 4; stepSize: 1; snapMode: Slider.SnapAlways
                    value: 2
                }

                Label { text: qsTr("Brightness: %1").arg(root.brightnessNames[brightness.value]) }
                Slider {
                    id: brightness
                    Layout.fillWidth: true
                    from: 0; to: 4; stepSize: 1; snapMode: Slider.SnapAlways
                    value: 3
                }
                Item { Layout.fillHeight: true }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Apply to keyboard")
                highlighted: true
                enabled: !root.controller.busy
                onClicked: root.controller.applyEffect(
                               root.info.mode, picker.value,
                               root.info.supportsRainbow && rainbowSwitch.checked,
                               root.firmwareSpeed, brightness.value)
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
}
