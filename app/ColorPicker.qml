import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Saturation/value square, hue strip and hex field.
ColumnLayout {
    id: root

    // `value` is the source of truth, so a typed hex is sent exactly as typed.
    // hue/sat/val only position the picker handles.
    property color value: "#00ff00"
    property real hue: 1 / 3
    property real sat: 1.0
    property real val: 1.0
    property string caption: ""   // small text right of the Hex field (for example "Colour 2 of 3")

    function commitHsv() { value = Qt.hsva(hue, sat, val, 1) }

    function setColor(c) {
        const h = c.hsvHue
        if (h >= 0) hue = h // grey has no hue, keep the previous one
        sat = c.hsvSaturation
        val = c.hsvValue
        value = c
    }

    spacing: 13 // the scale of the window: 5, 8, 13, 21, 34, 55

    // Saturation (x) / value (y)
    Item {
        id: square
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(144, width / 1.618) // golden proportions, never squeezed below 144
        Layout.minimumWidth: 200

        Rectangle {
            id: svBase
            anchors.fill: parent
            radius: 6
            color: Qt.hsva(root.hue, 1, 1, 1)
            clip: true
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "white" }
                    GradientStop { position: 1; color: "transparent" }
                }
            }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0; color: "transparent" }
                    GradientStop { position: 1; color: "black" }
                }
            }
        }
        Rectangle {
            x: root.sat * square.width - width / 2
            y: (1 - root.val) * square.height - height / 2
            width: 18; height: 18; radius: 9
            color: root.value
            border.color: "white"; border.width: 2
            Rectangle { anchors.fill: parent; anchors.margins: -1; radius: width / 2
                        color: "transparent"; border.color: "#80000000"; border.width: 1 }
        }
        MouseArea {
            anchors.fill: parent
            function pick(m) {
                root.sat = Math.max(0, Math.min(1, m.x / width))
                root.val = 1 - Math.max(0, Math.min(1, m.y / height))
                root.commitHsv()
            }
            onPressed: (m) => pick(m)
            onPositionChanged: (m) => pick(m)
        }
    }

    // Hue
    Item {
        id: strip
        Layout.fillWidth: true
        Layout.preferredHeight: 18
        Rectangle {
            anchors.fill: parent
            radius: 9
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0;   color: "#ff0000" }
                GradientStop { position: 0.167; color: "#ffff00" }
                GradientStop { position: 0.333; color: "#00ff00" }
                GradientStop { position: 0.5;   color: "#00ffff" }
                GradientStop { position: 0.667; color: "#0000ff" }
                GradientStop { position: 0.833; color: "#ff00ff" }
                GradientStop { position: 1.0;   color: "#ff0000" }
            }
        }
        Rectangle {
            x: root.hue * strip.width - width / 2
            anchors.verticalCenter: parent.verticalCenter
            width: 10; height: 24; radius: 5
            color: Qt.hsva(root.hue, 1, 1, 1)
            border.color: "white"; border.width: 2
        }
        MouseArea {
            anchors.fill: parent
            function pick(m) {
                root.hue = Math.max(0, Math.min(0.9999, m.x / width))
                root.commitHsv()
            }
            onPressed: (m) => pick(m)
            onPositionChanged: (m) => pick(m)
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Label { text: qsTr("Hex") }
        TextField {
            id: hexField
            objectName: "hexField"
            Layout.fillWidth: true
            text: root.value.toString()
            maximumLength: 24   // room for spaces around a pasted value
            validator: RegularExpressionValidator { regularExpression: /^\s*#?[0-9a-fA-F]{6}\s*$/ }
            onEditingFinished: {
                const typed = text.trim()
                if (/^#?[0-9a-fA-F]{6}$/.test(typed))
                    root.setColor(Qt.color(typed.startsWith("#") ? typed : "#" + typed))
                text = Qt.binding(() => root.value.toString())
            }
        }
        Label { visible: root.caption.length > 0; text: root.caption; color: palette.placeholderText }
    }
}
