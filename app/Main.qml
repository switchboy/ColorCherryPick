import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root
    required property var controller

    width: 820
    height: 720
    minimumWidth: 640
    minimumHeight: 660
    visible: true
    title: "ColorCherryPick"

    readonly property var brightnessNames: [qsTr("Off"), qsTr("Low"), qsTr("Medium"),
                                            qsTr("High"), qsTr("Full")]

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 16

        // Disconnected / permission banner
        Frame {
            Layout.fillWidth: true
            visible: !root.controller.connected && !root.controller.busy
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
                    text: qsTr("Reconnect")
                    onClicked: root.controller.reconnect()
                }
            }
        }

        Label {
            text: qsTr("Preview (nothing is sent until you press Apply)")
            opacity: 0.7
        }

        KeyboardPreview {
            Layout.fillWidth: true
            Layout.maximumWidth: 640
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredHeight: width / 15.6 * 6.4
            glow: picker.value
            level: brightness.value
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 32

            ColorPicker {
                id: picker
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: 10

                Label { text: qsTr("Brightness: %1").arg(root.brightnessNames[brightness.value]) }
                Slider {
                    id: brightness
                    Layout.fillWidth: true
                    from: 0; to: 4; stepSize: 1; snapMode: Slider.SnapAlways
                    value: 2
                }
                RowLayout {
                    Layout.fillWidth: true
                    Repeater {
                        model: root.brightnessNames
                        Label {
                            required property string modelData
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: modelData
                            font.pixelSize: 11
                            opacity: 0.6
                        }
                    }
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
                onClicked: root.controller.apply(picker.value, brightness.value)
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
