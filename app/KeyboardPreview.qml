import QtQuick

// Animated, simplified keyboard drawing driven by PreviewAnimator. An approximation of
// the firmware effects. Clicking a key simulates a press (for the reactive modes); it
// never reads the real keyboard.
Item {
    id: root
    required property var animator

    readonly property real unit: width / (animator.width + 0.6)
    readonly property real gap: unit * 0.1

    implicitHeight: unit * (animator.height + 0.6)

    // Colours that never change, created once instead of per key and per frame.
    readonly property color frameEdge: Qt.color("#2a2d33")
    readonly property color keyBase: Qt.color("#202328")
    readonly property color keyEdge: Qt.color("#30343b")

    function mix(a, b, t) {
        return Qt.rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1)
    }

    Rectangle {
        id: frame
        anchors.fill: parent
        radius: root.unit * 0.3
        color: "#16181c"
        border.width: 2
        border.color: root.mix(root.frameEdge, glow, 0.5)

        // The frame picks up the colour of a key near the middle for a soft halo.
        readonly property color glow: root.animator.colors.length > 0
                                      ? root.animator.colors[Math.floor(root.animator.colors.length / 2)]
                                      : "#000000"
    }

    Item {
        anchors.centerIn: parent
        width: root.animator.width * root.unit
        height: root.animator.height * root.unit

        Repeater {
            model: root.animator.keys.length

            Rectangle {
                id: keycap
                required property int index
                readonly property var geometry: root.animator.keys[index]
                readonly property color lit: root.animator.colors[index]

                x: (geometry.x - geometry.w / 2) * root.unit + root.gap / 2
                y: (geometry.y - geometry.h / 2) * root.unit + root.gap / 2
                width: geometry.w * root.unit - root.gap
                height: geometry.h * root.unit - root.gap
                radius: root.unit * 0.12
                color: root.mix(root.keyBase, lit, 0.45)
                border.width: 1.5
                border.color: root.mix(root.keyEdge, lit, 1.0)

                MouseArea {
                    anchors.fill: parent
                    onPressed: root.animator.press(keycap.index)
                }
            }
        }
    }
}
