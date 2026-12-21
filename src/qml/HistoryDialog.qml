// What was done since the project was opened: a click goes back to that step, or forth again
import QtQuick
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    title: "History"
    width: 420
    onOpened: list.reveal()

    Text {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: "Click a step to go back to it. The ones after it stay here until you change something else."
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 340
        radius: 8
        color: Theme.field
        border.width: 1
        border.color: Theme.border
        HListView {
            id: list
            anchors.fill: parent
            anchors.margins: 6
            clip: true
            // The latest on top. Not followed while hidden: it changes with every edit
            model: dlg.visible ? Studio.history.length : 0
            function reveal() { positionViewAtIndex(count - 1 - Studio.historyIndex, ListView.Center) }
            delegate: Rectangle {
                readonly property int step: list.count - 1 - index
                readonly property bool current: step === Studio.historyIndex
                width: list.width - 8
                height: 28
                radius: 5
                color: current ? Theme.accent : hover.hovered ? Theme.hover : "transparent"
                HoverHandler { id: hover }
                TapHandler { onTapped: Studio.goToHistory(step) }
                Text {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    text: Studio.history[step] === "Open" ? "Project opened" : Studio.history[step] || ""
                    color: current ? "#ffffff" : step > Studio.historyIndex ? Theme.textDim : Theme.text
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize
                }
            }
        }
    }
    buttons: [
        HButton { text: "Undo"; enabled: Studio.canUndo; onClicked: Studio.undo() },
        HButton { text: "Redo"; enabled: Studio.canRedo; onClicked: Studio.redo() },
        Item { Layout.fillWidth: true },
        HButton { text: "Close"; onClicked: dlg.close() }
    ]
}
