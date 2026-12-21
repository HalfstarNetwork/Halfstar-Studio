// Piano roll: the selected track on the section of the Sequencer, with a velocity lane below
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    color: Theme.panel
    onVisibleChanged: if (visible) roll.forceActiveFocus()   // its keys work at once
    readonly property bool roomy: width > 1230   // labels only when everything still fits

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Toolbar {
            Layout.fillWidth: true
            Text {
                text: roll.headerText
                color: Theme.text
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize + 0.5
                font.weight: Font.DemiBold
                Layout.maximumWidth: panel.roomy ? 240 : 130
                elide: Text.ElideRight
            }
            SectionBar {}
            HButton {
                visible: roll.repeats
                text: "Write repeats"
                iconName: "loop"
                onClicked: roll.writeRepeats()
                T.ToolTip.visible: hovered
                T.ToolTip.delay: 600
                T.ToolTip.text: "This clip repeats a shorter pattern (lighter notes). Writes them out, to change each bar on its own."
            }
            HButton {
                text: "Write & edit"
                iconName: "chord"
                visible: roll.hasTools
                onClicked: roll.showToolsMenu()
                T.ToolTip.visible: hovered
                T.ToolTip.delay: 600
                T.ToolTip.text: "Chords, basslines and melodies by style, arpeggiator, strum, chop, MIDI…"
            }
            Item { implicitWidth: 4 }
            ToolLabel { text: "Snap"; visible: panel.roomy }
            HComboBox {
                implicitWidth: 116
                model: roll.snapNames
                currentIndex: roll.snapIndex
                onActivated: (i) => roll.snapIndex = i
            }
            ToolLabel { text: "Scale"; visible: panel.roomy }
            HComboBox {
                implicitWidth: 64
                model: roll.rootNames
                currentIndex: roll.scaleRoot
                onActivated: (i) => roll.setScale(i, roll.scaleIndex)
            }
            HComboBox {
                implicitWidth: 126
                model: roll.scaleNames
                currentIndex: roll.scaleIndex
                onActivated: (i) => roll.setScale(roll.scaleRoot, i)
            }
            HCheckBox {
                text: "Slide"
                checked: roll.slideMode
                onToggled: roll.slideMode = checked
                T.ToolTip.visible: hovered
                T.ToolTip.delay: 600
                T.ToolTip.text: "New notes glide from the previous one (808). Double-click a note to toggle."
            }
            Item { implicitWidth: 8; visible: roll.chordNames.length > 0 }
            ToolLabel { text: "Chord"; visible: panel.roomy && roll.chordNames.length > 0 }
            HComboBox {
                visible: roll.chordNames.length > 0
                implicitWidth: 130
                model: ["Chord: off"].concat(roll.chordNames)
                currentIndex: roll.chordMode + 1
                onActivated: (i) => roll.chordMode = i - 1
            }
            HIconButton {
                iconName: "gear"
                tip: "Piano roll options"
                onClicked: options.popup()
                HMenu {
                    id: options
                    T.Action { text: "Only notes of the scale"; checkable: true; checked: roll.snapToScale; onTriggered: roll.snapToScale = checked }
                    T.Action { text: "Show the notes of the other tracks"; checkable: true; checked: roll.ghostNotes; onTriggered: roll.ghostNotes = checked }
                }
            }
            Item { Layout.fillWidth: true }
            HIconButton { iconName: "zoom-out"; tip: "Zoom out"; onClicked: roll.zoom(1 / 1.4) }
            HIconButton { iconName: "zoom-in"; tip: "Zoom in"; onClicked: roll.zoom(1.4) }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            PianoRollView { id: roll; anchors.fill: parent }
            CanvasScrollBar { id: vbar; canvas: roll; orientation: Qt.Vertical; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.bottomMargin: hbar.visible ? hbar.height : 0 }
            CanvasScrollBar { id: hbar; canvas: roll; orientation: Qt.Horizontal; anchors.left: parent.left; anchors.leftMargin: roll.keysWidth; anchors.right: parent.right; anchors.rightMargin: vbar.visible ? vbar.width : 0; anchors.bottom: parent.bottom }

            // No clip to edit
            Rectangle {
                anchors.fill: parent
                visible: !roll.hasInstrument
                color: Theme.panel
                Column {
                    anchors.centerIn: parent
                    spacing: 14
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        horizontalAlignment: Text.AlignHCenter
                        text: "No notes on this track.\nPick an instrument in the Sequencer, or add one."
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pointSize: Theme.fontSize
                    }
                    HButton { anchors.horizontalCenter: parent.horizontalCenter; primary: true; text: "Open the Sequencer"; onClicked: Studio.panelRequested("sequencer") }
                }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
        VelocityView {
            roll: roll
            Layout.fillWidth: true
            Layout.preferredHeight: 76
            visible: roll.hasClip
        }
    }
}
