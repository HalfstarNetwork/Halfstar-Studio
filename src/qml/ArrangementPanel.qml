// Arrangement: tracks and their clips on the timeline
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    color: Theme.panel
    onVisibleChanged: if (visible) arr.forceActiveFocus()   // its keys work at once

    TrackList { id: tracks }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Toolbar {
            Layout.fillWidth: true
            Repeater {
                model: [
                    { icon: "select", tip: "Select  (Alt+1)\nDraw a box around clips to pick several" },
                    { icon: "pencil", tip: "Pencil  (Alt+2)\nClick to create a clip, drag to move it, drag its edges to resize it. Ctrl+drag: linked copy. Shift+click: select several" },
                    { icon: "scissors", tip: "Scissors  (Alt+3)\nClick a clip to cut it in two" },
                    { icon: "eraser", tip: "Eraser  (Alt+4)\nClick clips to delete them" }
                ]
                delegate: HIconButton {
                    iconName: modelData.icon
                    tip: modelData.tip
                    checkable: true
                    checked: arr.tool === index
                    onClicked: arr.tool = index
                }
            }
            Item { implicitWidth: 10 }
            ToolLabel { text: "Snap" }
            HComboBox {
                implicitWidth: 96
                readonly property var ticks: [384, 96, 24, 1]
                model: ["Bar", "Beat", "1/16", "Off"]
                currentIndex: ticks.indexOf(arr.snapChoice)
                onActivated: (i) => arr.snapChoice = ticks[i]
                tip: "Grid\nClips stick to these divisions when you move them"
            }
            Item { implicitWidth: 10 }
            HButton {
                text: "Loop"
                iconName: "loop"
                checkable: true
                checked: arr.looping
                onClicked: arr.looping = checked
                tip: "Loop\nRepeats the blue section of the ruler. Drag in the lower part of the ruler to choose it"
            }
            HButton {
                text: "Duplicate section"
                iconName: "copy"
                onClicked: arr.duplicateSection()
                tip: "Duplicate section\nCopies the looped bars of every track right after them; the rest of the song moves right"
            }
            HButton {
                text: "Section"
                flat: true
                onClicked: arr.showSectionMenu()
                tip: "Section\nName, insert or delete bars on every track at once"
            }
            HButton {
                text: "Write automation"
                iconName: "pencil"
                checkable: true
                checked: Studio.writing
                onClicked: Studio.setWriting(checked)
                tip: "Write automation\nWhile the song plays, what you do with the knobs, the faders and your MIDI controller is written as automation. Where you touch nothing, the curves stay as they are"
            }
            PluginButtons { place: "arrangement" }
            Item { Layout.fillWidth: true }
            HIconButton { iconName: "follow"; checkable: true; checked: arr.follow; tip: "Follow\nThe view moves along with the music"; onClicked: arr.follow = checked }
        }

        SongOverview { Layout.fillWidth: true; Layout.preferredHeight: 30; view: arr }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            ArrangementView { id: arr; anchors.fill: parent; Accessible.role: Accessible.Table; Accessible.name: "Arrangement"; Accessible.description: "Up, down, Ctrl with left or right: go from clip to clip. Enter: open it" }
            Shortcut { sequence: Shortcuts.keys.zoomSelection; enabled: arr.visible; onActivated: arr.zoomToSelection() }
            Shortcut { sequence: Shortcuts.keys.deleteGap; enabled: arr.activeFocus; onActivated: arr.deleteAndClose() }
            TrackLevels { view: arr; anchors.left: parent.left; width: arr.leftMargin; anchors.top: parent.top; anchors.topMargin: arr.topMargin; anchors.bottom: parent.bottom }
            CanvasScrollBar { id: vbar; canvas: arr; orientation: Qt.Vertical; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.topMargin: arr.topMargin }
            Playhead { canvas: arr; from: arr.topMargin - 11 }
            StudioDropArea {
                anchors.fill: parent
                onEntered: (drag) => arr.dragHover(drag.x, drag.y, true)
                onPositionChanged: (drag) => arr.dragHover(drag.x, drag.y, true)
                onExited: arr.dragHover(0, 0, false)
                onItemsDropped: (items, x, y) => arr.dropItems(items, x, y)
            }
        }
        TakesPanel { Layout.fillWidth: true; visible: clipBar.showTakes && Clips.takes > 1 }
        ClipBar { id: clipBar; Layout.fillWidth: true; canvas: arr }
        CanvasFooter { Layout.fillWidth: true; canvas: arr }
    }
}
