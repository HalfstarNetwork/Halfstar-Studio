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
                tip: "Swing\nDelays every other step, so the rhythm bounces instead of being straight"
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
                tip: "Groove\nFills the whole kit with a drum pattern of a style, and adds the sounds that are missing"
            }
            HIconButton {
                iconName: "bands"; checkable: true; checked: panel.graph
                tip: "Graph\nShows how loud, how high and how fast each step of the selected row is"
                onClicked: { panel.graph = checked; Prefs.setValue("sequencer/showGraph", checked) }
            }
            HButton {
                text: "Clear"
                flat: true
                onClicked: seq.clearSection()
                tip: "Clear\nEmpties every row of this section. Ctrl+Z brings it back"
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            SequencerView {
                id: seq
                Accessible.role: Accessible.Table
                Accessible.name: "Sequencer"
                Accessible.description: "Arrows: go through the steps. Enter: add or remove a hit"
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
            Layout.preferredHeight: panel.graph ? 126 : 0
            visible: panel.graph && !seq.empty
            Rectangle { width: seq.leftMargin; height: parent.height; color: Theme.panel }
            StepGraph { id: graph; anchors.fill: parent; view: seq }
            Rectangle { width: parent.width; height: 1; color: Theme.border }
            Column {
                x: 12; y: 10
                width: seq.leftMargin - 22
                spacing: 6
                Text { width: parent.width; elide: Text.ElideRight; text: graph.track; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
                Flow {
                    width: parent.width
                    spacing: 4
                    Repeater {
                        model: ["Velocity", "Pitch", "Roll", "Chance", "Timing", "Turns", "Pan", "Fine"]
                        FilterChip { text: modelData; tip: ["Velocity\nHow loud each step is", "Pitch\nThe note of each step", "Roll\nRepeats a step quickly: hi-hat rolls and triplets", "Chance\nHow often each step plays, drawn at each repeat: a loop that never sounds quite the same", "Timing\nA step a little early (up) or late (down): snares that drag, hi-hats that push", "Turns\nSteps that wait for their turn as the loop repeats: one time out of two, the last of four, only the first time. A bar becomes a phrase", "Pan\nWhere each step is: right (up) or left (down). Hi-hats that go from one ear to the other", "Fine\nThe tuning of each step, in cents: a snare a little lower than the one before"][index]; checked: graph.mode === index; onClicked: graph.mode = index }
                    }
                }
                Row {
                    spacing: 6
                    HButton { text: "Row tools"; iconName: "gear"; tip: "Row tools\nFill, shift, reverse, humanize, accents, copy to another row"; implicitHeight: 24; onClicked: graph.showToolsMenu() }
                    HButton {
                        visible: graph.length > 0
                        readonly property int bar: { const m = Studio.meter.split("/"); return m[0] * 16 / m[1] }
                        text: graph.length % bar ? graph.length + " st" : graph.length === bar ? "1 bar" : graph.length / bar + " bars"
                        tip: "Length of the row\nIt repeats after this many steps. A row of 12 steps against one of 16 changes its place at every bar"
                        leftPadding: 9; rightPadding: 9
                        implicitWidth: 60
                        implicitHeight: 24
                        onClicked: graph.showLengthMenu()
                    }
                }
            }
        }
        CanvasFooter { Layout.fillWidth: true; canvas: seq }
    }
}
