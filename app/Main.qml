import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root
    width: 420
    height: 320
    visible: true
    title: "ColorCherryPick"

    ColumnLayout {
        anchors.centerIn: parent
        spacing: 12

        Label {
            text: "ColorCherryPick"
            font.pixelSize: 24
            Layout.alignment: Qt.AlignHCenter
        }
        Label {
            text: "No keyboard connected yet"
            opacity: 0.7
            Layout.alignment: Qt.AlignHCenter
        }
    }
}
