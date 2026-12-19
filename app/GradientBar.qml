import QtQuick

// The gradient as a bar with one draggable marker per colour stop. Dragging only asks the model to
// move the stop (the model keeps the order and clamps against the neighbours); the markers then follow
// the model, so what is shown is always what is used.
Item {
    id: root
    required property var gradient      // GradientEditor
    property int selectedStop: 0
    signal stopSelected(int index)

    SystemPalette { id: pal } // strokes follow the theme: white on a dark one, dark on a light one
    readonly property real barHeight: 28
    readonly property real markerWidth: 18
    implicitHeight: barHeight + 26

    // The gradient itself, drawn as thin slices.
    Row {
        id: bar
        objectName: "gradientBar"
        y: 4
        width: root.width
        height: root.barHeight
        // The model is a COUNT, not the list of colours: a list model is rebuilt whenever its
        // contents change, which would recreate every slice on every pixel of a drag. With a count the
        // slices live on and only their colour binding is re-evaluated.
        Repeater {
            model: root.gradient.barColors.length
            Rectangle {
                required property int index
                width: bar.width / root.gradient.barColors.length
                height: bar.height
                color: root.gradient.barColors[index]
            }
        }
    }
    Rectangle { // outline
        x: bar.x; y: bar.y; width: bar.width; height: bar.height
        color: "transparent"; radius: 3
        border.color: Qt.alpha(pal.windowText, 0.5); border.width: 1
    }

    // One marker per stop. The model is the NUMBER of stops: if it were the list of stops, every move
    // would rebuild the delegates and destroy the marker that is being dragged in the middle of the drag.
    Repeater {
        model: root.gradient.stops.length
        delegate: Item {
            id: marker
            required property int index
            readonly property var stop: root.gradient.stops[index] ?? ({position: 0, color: "white"})
            objectName: "stopMarker" + index
            readonly property bool selected: index === root.selectedStop

            x: stop.position * bar.width - width / 2
            y: 0
            width: 26                    // wider than what is drawn, so it is easy to grab
            height: root.implicitHeight

            // the visible marker: a stalk through the bar and a coloured knob below it
            Rectangle {
                x: (parent.width - 3) / 2; y: 0; width: 3; height: root.barHeight + 12
                color: marker.selected ? pal.windowText : Qt.alpha(pal.windowText, 0.7)
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: root.barHeight + 2
                width: root.markerWidth; height: root.markerWidth; radius: root.markerWidth / 2
                color: marker.stop.color
                border.width: marker.selected ? 3 : 2
                border.color: marker.selected ? pal.windowText : Qt.alpha(pal.windowText, 0.75)
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.SizeHorCursor
                onPressed: root.stopSelected(marker.index)
                onPositionChanged: (mouse) => {
                    if (!pressed) return
                    const x = mapToItem(bar, mouse.x, 0).x
                    root.gradient.moveStop(marker.index, x / bar.width)
                }
            }
        }
    }
}
