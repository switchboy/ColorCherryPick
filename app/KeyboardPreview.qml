import QtQuick

// Keyboard drawing. It shows whatever colours it is given (the animated preview or the per-key
// editor) and reports clicks; what a click means is decided by the page. It never reads the
// real keyboard.
Item {
    id: root
    required property var keys        // [{x, y, w, h}] in key units
    required property var colors      // one colour per key
    required property real unitsWide
    required property real unitsHigh
    property real offsetX: 0           // top left of the box around the visible keys
    property real offsetY: 0
    property var visibleKeys: []       // one bool per key; empty = all drawn
    signal keyPressed(int index, int button) // button: Qt.LeftButton or Qt.RightButton

    readonly property real unit: width / (unitsWide + 0.6)
    readonly property real gap: unit * 0.1

    implicitHeight: unit * (unitsHigh + 0.6)

    // Colours that never change, created once instead of per key and per frame.
    readonly property color frameEdge: Qt.color("#2a2d33")
    readonly property color keyBase: Qt.color("#202328")
    readonly property color keyEdge: Qt.color("#30343b")

    // The key nearest the middle of the list that this keyboard actually has: a hidden key keeps its stored colour and
    // must not tint the frame.
    function glowIndex() {
        const n = root.colors.length
        const mid = Math.floor(n / 2)
        for (let d = 0; d < n; ++d) {
            for (const i of [mid + d, mid - d]) {
                if (i >= 0 && i < n && (root.visibleKeys.length === 0 || root.visibleKeys[i] === true)) return i
            }
        }
        return -1
    }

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
        readonly property color glow: {
            const i = root.glowIndex()
            return i >= 0 ? root.colors[i] : "#000000"
        }
    }

    Item {
        anchors.centerIn: parent
        width: root.unitsWide * root.unit
        height: root.unitsHigh * root.unit

        Repeater {
            model: root.keys.length

            Rectangle {
                id: keycap
                required property int index
                readonly property var geometry: root.keys[index]
                readonly property color lit: root.colors[index]

                visible: root.visibleKeys.length === 0 || root.visibleKeys[index] === true
                x: (geometry.x - geometry.w / 2 - root.offsetX) * root.unit + root.gap / 2
                y: (geometry.y - geometry.h / 2 - root.offsetY) * root.unit + root.gap / 2
                width: geometry.w * root.unit - root.gap
                height: geometry.h * root.unit - root.gap
                radius: root.unit * 0.12
                color: root.mix(root.keyBase, lit, 0.45)
                border.width: 1.5
                border.color: root.mix(root.keyEdge, lit, 1.0)

                MouseArea {
                    anchors.fill: parent
                    enabled: keycap.visible   // a key the keyboard does not have takes no clicks
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onPressed: (mouse) => root.keyPressed(keycap.index, mouse.button)
                }
            }
        }
    }
}
