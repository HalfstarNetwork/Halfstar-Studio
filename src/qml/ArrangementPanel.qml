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
                    { icon: "select", tip: "Select: draw a box around clips (Alt+1)" },
                    { icon: "pencil", tip: "Pencil: create, move and resize clips (Alt+2) · Ctrl+drag: linked copy, Shift+click: select several" },
                    { icon: "scissors", tip: "Scissors: split a clip in two (Alt+3)" },
                    { icon: "eraser", tip: "Eraser: delete clips (Alt+4)" }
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
                currentIndex: ticks.indexOf(arr.snapTicks)
                onActivated: (i) => arr.snapTicks = ticks[i]
            }
            Item { implicitWidth: 10 }
            HButton {
                text: "Loop"
                iconName: "loop"
                checkable: true
                checked: arr.looping
                onClicked: arr.looping = checked
                T.ToolTip.visible: hovered
                T.ToolTip.delay: 600
                T.ToolTip.text: "Loop the section (drag in the lower part of the ruler to set it)"
            }
            HButton {
                text: "Duplicate section"
                iconName: "copy"
                onClicked: arr.duplicateSection()
                T.ToolTip.visible: hovered
                T.ToolTip.delay: 600
                T.ToolTip.text: "Copies the loop section on every track right after it (linked copies); the rest of the song moves right"
            }
            HButton {
                text: "Section"
                flat: true
                onClicked: arr.showSectionMenu()
                T.ToolTip.visible: hovered
                T.ToolTip.delay: 600
                T.ToolTip.text: "Name, insert or delete bars on every track at once"
            }
            PluginButtons { place: "arrangement" }
            Item { Layout.fillWidth: true }
            HIconButton { iconName: "follow"; checkable: true; checked: arr.follow; tip: "Follow the playhead"; onClicked: arr.follow = checked }
        }

        SongOverview { Layout.fillWidth: true; Layout.preferredHeight: 30; view: arr }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            ArrangementView { id: arr; anchors.fill: parent }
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
        ClipBar { Layout.fillWidth: true; canvas: arr }
        CanvasFooter { Layout.fillWidth: true; canvas: arr }
    }
}
