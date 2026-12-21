// Step sequencer: one row per instrument over the loop section
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    color: Theme.panel
    onVisibleChanged: if (visible) seq.forceActiveFocus()   // its keys work at once

    property bool graph: Prefs.value("sequencer/showGraph", true) !== "false" && Prefs.value("sequencer/showGraph", true) !== false
    TrackList { id: tracks }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Toolbar {
            Layout.fillWidth: true
            SectionBar {}
            Item { implicitWidth: 10 }
            ToolLabel { text: "Swing" }
            HSlider {
                implicitWidth: 110
                from: 0; to: 1
                value: seq.swing
                onMoved: seq.setSwing(value, false)
                onPressedChanged: if (!pressed) seq.setSwing(value, true)
            }
            ToolLabel { text: Math.round(seq.swing * 100) + " %"; Layout.preferredWidth: 40 }
            PluginButtons { place: "sequencer" }
            Item { Layout.fillWidth: true }
            HButton {
                text: "Groove"
                iconName: "dice"
                visible: seq.hasGrooves
                onClicked: seq.showGrooveMenu()
                T.ToolTip.visible: hovered
                T.ToolTip.delay: 600
                T.ToolTip.text: "Fills the whole kit with a drum groove, by style"
            }
            HIconButton {
                iconName: "bands"; checkable: true; checked: panel.graph
                tip: "Velocity, pitch and rolls of the selected row"
                onClicked: { panel.graph = checked; Prefs.setValue("sequencer/showGraph", checked) }
            }
            HButton {
                text: "Clear"
                flat: true
                onClicked: seq.clearSection()
                T.ToolTip.visible: hovered
                T.ToolTip.delay: 600
                T.ToolTip.text: "Empties every row of this section (Ctrl+Z to undo)"
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            SequencerView {
                id: seq
                anchors.fill: parent
            }
            CanvasScrollBar { id: vbar; canvas: seq; orientation: Qt.Vertical; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.topMargin: seq.topMargin }

            Text {
                visible: seq.empty
                x: 14; y: 40
                width: 180
                wrapMode: Text.WordWrap
                text: "No instrument yet.\nClick “Add track”, or drop a sound or an instrument here."
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize
            }
            StudioDropArea {
                anchors.fill: parent
                onEntered: (drag) => seq.dragHover(drag.x, drag.y, true)
                onPositionChanged: (drag) => seq.dragHover(drag.x, drag.y, true)
                onExited: seq.dragHover(0, 0, false)
                onItemsDropped: (items, x, y) => seq.dropItems(items, x, y)
            }
        }
        // Graph of the selected row
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: panel.graph ? 118 : 0
            visible: panel.graph && !seq.empty
            Rectangle { width: seq.leftMargin; height: parent.height; color: Theme.panel }
            StepGraph { id: graph; anchors.fill: parent; view: seq }
            Rectangle { width: parent.width; height: 1; color: Theme.border }
            Column {
                x: 12; y: 10
                width: seq.leftMargin - 22
                spacing: 8
                Text { width: parent.width; elide: Text.ElideRight; text: graph.track; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
                Row {
                    spacing: 4
                    Repeater {
                        model: ["Velocity", "Pitch", "Roll"]
                        FilterChip { text: modelData; checked: graph.mode === index; onClicked: graph.mode = index }
                    }
                }
                HButton { text: "Row tools"; iconName: "gear"; implicitHeight: 24; onClicked: graph.showToolsMenu() }
            }
        }
        CanvasFooter { Layout.fillWidth: true; canvas: seq }
    }
}
