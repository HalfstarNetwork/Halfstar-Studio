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
                    { icon: "pencil", tip: "Pencil: create, move and resize clips (Ctrl+drag: linked copy)" },
                    { icon: "scissors", tip: "Scissors: split a clip in two" },
                    { icon: "eraser", tip: "Eraser: delete clips" }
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
            Item { Layout.fillWidth: true }
            HIconButton { iconName: "zoom-out"; tip: "Zoom out"; onClicked: arr.zoom(1 / 1.4) }
            HIconButton { iconName: "zoom-in"; tip: "Zoom in (Ctrl+wheel)"; onClicked: arr.zoom(1.4) }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            ArrangementView { id: arr; anchors.fill: parent }
            CanvasScrollBar { id: vbar; canvas: arr; orientation: Qt.Vertical; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.bottomMargin: hbar.visible ? hbar.height : 0 }
            CanvasScrollBar { id: hbar; canvas: arr; orientation: Qt.Horizontal; anchors.left: parent.left; anchors.leftMargin: 200; anchors.right: parent.right; anchors.rightMargin: vbar.visible ? vbar.width : 0; anchors.bottom: parent.bottom }
            DropArea {
                anchors.fill: parent
                keys: ["text/uri-list", "application/x-halfstar-instrument"]
                function itemsOf(drop) {
                    const l = drop.urls.map(u => u.toString())
                    if (drop.formats.indexOf("application/x-halfstar-instrument") >= 0) l.push(drop.getDataAsString("application/x-halfstar-instrument"))
                    return l
                }
                onEntered: (drag) => arr.dragHover(drag.x, drag.y, true)
                onPositionChanged: (drag) => arr.dragHover(drag.x, drag.y, true)
                onExited: arr.dragHover(0, 0, false)
                onDropped: (drop) => { arr.dropItems(itemsOf(drop), drop.x, drop.y); drop.accept(Qt.CopyAction) }
            }
        }
    }
}
