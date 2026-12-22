// The words and the chords on paper
import QtQuick
import QtQuick.Layouts
import Halfstar.Core
import Halfstar.Lyrics

ColumnLayout {
    id: page
    property alias view: sheet
    spacing: 0
    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true
        SheetView { id: sheet; anchors.fill: parent }
        CanvasScrollBar { canvas: sheet; orientation: Qt.Vertical; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 14
            visible: sheet.chords && !sheet.hasChords && Lyrics.sung > 0
            text: Lyrics.timed === 0 ? "Time the lines to see the chords over the words" : "No chords were found in the tracks of the song"
            color: "#6e6e76"
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize
        }
    }
    CanvasFooter { Layout.fillWidth: true; canvas: sheet }
}
