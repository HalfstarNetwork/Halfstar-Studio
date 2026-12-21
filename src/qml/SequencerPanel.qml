// Step sequencer: one row per instrument over the loop section
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    color: Theme.panel

    TrackList { id: tracks }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Toolbar {
            Layout.fillWidth: true
            HIconButton { iconName: "left"; tip: "Previous section"; onClicked: seq.moveSection(-1) }
            Text {
                Layout.preferredWidth: 120
                horizontalAlignment: Text.AlignHCenter
                text: seq.sectionText
                color: Theme.text
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize
                font.weight: Font.DemiBold
            }
            HIconButton { iconName: "right"; tip: "Next section"; onClicked: seq.moveSection(1) }
            HComboBox {
                id: lengthBox
                implicitWidth: 110
                model: [ { text: "1 bar", bars: 1 }, { text: "2 bars", bars: 2 }, { text: "4 bars", bars: 4 }, { text: "8 bars", bars: 8 } ]
                textRole: "text"
                currentIndex: [1, 2, 4, 8].indexOf(seq.lengthBars)
                onActivated: (i) => seq.setLengthBars(model[i].bars)
            }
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
            CanvasScrollBar { id: vbar; canvas: seq; orientation: Qt.Vertical; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.bottomMargin: hbar.visible ? hbar.height : 0 }
            CanvasScrollBar { id: hbar; canvas: seq; orientation: Qt.Horizontal; anchors.left: parent.left; anchors.right: parent.right; anchors.rightMargin: vbar.visible ? vbar.width : 0; anchors.bottom: parent.bottom }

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
            DropArea {
                anchors.fill: parent
                keys: ["text/uri-list", "application/x-halfstar-instrument"]
                function itemsOf(drop) {
                    const l = drop.urls.map(u => u.toString())
                    if (drop.formats.indexOf("application/x-halfstar-instrument") >= 0) l.push(drop.getDataAsString("application/x-halfstar-instrument"))
                    return l
                }
                onEntered: (drag) => seq.dragHover(drag.x, drag.y, true)
                onPositionChanged: (drag) => seq.dragHover(drag.x, drag.y, true)
                onExited: seq.dragHover(0, 0, false)
                onDropped: (drop) => { seq.dropItems(itemsOf(drop), drop.x, drop.y); drop.accept(Qt.CopyAction) }
            }
        }
    }
}
