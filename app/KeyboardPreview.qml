import QtQuick

// Stylised keyboard that glows in the chosen colour. Purely a preview, it never
// talks to the keyboard.
Item {
    id: root
    property color glow: "#00ff00"
    property int level: 2 // 0 (off) .. 4 (full)

    readonly property real intensity: [0.0, 0.3, 0.55, 0.8, 1.0][Math.max(0, Math.min(4, level))]
    readonly property real unit: width / 15.6
    readonly property real gap: unit * 0.1

    // Key widths in key units; negative numbers are spacing.
    readonly property var rows: [
        [1, -0.5, 1, 1, 1, 1, -0.5, 1, 1, 1, 1, -0.5, 1, 1, 1, 1],
        [1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2],
        [1.5, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1.5],
        [1.75, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2.25],
        [2.25, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2.75],
        [1.25, 1.25, 1.25, 6.25, 1.25, 1.25, 1.25, 1.25]
    ]

    implicitHeight: unit * (rows.length + 0.4)

    function mix(a, b, t) {
        return Qt.rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1)
    }

    Rectangle {
        anchors.fill: parent
        radius: root.unit * 0.3
        color: "#16181c"
        border.color: root.mix(Qt.color("#2a2d33"), root.glow, root.intensity * 0.6)
        border.width: 2
    }

    Column {
        anchors.centerIn: parent
        spacing: root.gap
        Repeater {
            model: root.rows
            Row {
                spacing: root.gap
                required property var modelData
                Repeater {
                    model: modelData
                    Item {
                        required property real modelData
                        width: Math.abs(modelData) * root.unit - root.gap
                        height: root.unit - root.gap
                        Rectangle {
                            anchors.fill: parent
                            visible: parent.modelData > 0
                            radius: root.unit * 0.12
                            color: root.mix(Qt.color("#202328"), root.glow, root.intensity * 0.35)
                            border.color: root.mix(Qt.color("#30343b"), root.glow, root.intensity)
                            border.width: 1.5
                        }
                    }
                }
            }
        }
    }
}
