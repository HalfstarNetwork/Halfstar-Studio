// Live: the clips of the song, launched by hand
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core
import Halfstar.Live

Rectangle {
    color: Theme.panel

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Toolbar {
            Layout.fillWidth: true
            ToolLabel { text: "Start" }
            HComboBox {
                implicitWidth: 112
                model: view.gridNames
                currentIndex: view.grid
                onActivated: (i) => view.grid = i
                tip: "When clips start\nA clip waits for the next bar, so that it is always in time with the others"
            }
            Item { implicitWidth: 6 }
            HButton { text: "Stop all"; iconName: "stop"; enabled: view.live; onClicked: view.stopAll(); tip: "Stop all\nThe clips stop together, on the next bar" }
            HButton { text: "Back to the song"; iconName: "song"; enabled: view.live; onClicked: view.backToSong(); tip: "Back to the song\nPlays the Arrangement again, from where it was" }
            Item { implicitWidth: 6 }
            HButton { text: "Keep what I played"; iconName: "capture"; enabled: view.canKeep; onClicked: view.keep(); tip: "Keep what I played\nWrites it in the Arrangement, after the end of the song" }
            Item { Layout.fillWidth: true }
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            LiveView { id: view; anchors.fill: parent }
            CanvasScrollBar { canvas: view; orientation: Qt.Vertical; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.topMargin: view.topMargin }
            Text {
                anchors.centerIn: parent
                visible: view.empty
                horizontalAlignment: Text.AlignHCenter
                text: "The clips of the Arrangement appear here.\nWrite a few beats and melodies first."
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize
            }
        }
        CanvasFooter { Layout.fillWidth: true; canvas: view }
    }
}
