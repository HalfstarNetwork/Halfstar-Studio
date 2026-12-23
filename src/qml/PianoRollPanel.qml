// Piano roll: the selected track on the section of the Sequencer, with a velocity lane below
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    color: Theme.panel
    onVisibleChanged: if (visible) roll.forceActiveFocus()   // its keys work at once
    readonly property bool roomy: width > (roll.repeats ? 1360 : 1230)   // labels only when everything still fits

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
                text: panel.roomy ? "Write repeats" : "Repeats"
                iconName: "loop"
                onClicked: roll.writeRepeats()
                tip: "Write repeats\nThis clip repeats a shorter pattern (lighter notes). Writes them out, to change each bar on its own."
            }
            HButton {
                text: "Write & edit"
                iconName: "chord"
                visible: roll.hasInstrument
                onClicked: roll.showToolsMenu()
                tip: "Write & edit\nChords, basslines and melodies by style, arpeggiator, strum, split, join, MIDI…"
            }
            Item { implicitWidth: 4 }
            ToolLabel { text: "Snap"; visible: panel.roomy }
            HComboBox {
                implicitWidth: 116
                model: roll.snapNames
                currentIndex: roll.snapIndex
                onActivated: (i) => roll.snapIndex = i
                tip: "Grid\nNotes stick to these divisions when you draw or move them"
            }
            ToolLabel { text: "Scale"; visible: panel.roomy }
            HComboBox {
                implicitWidth: 64
                model: roll.rootNames
                currentIndex: roll.scaleRoot
                onActivated: (i) => roll.setScale(i, roll.scaleIndex)
                tip: "Root note\nThe note the song feels at home on"
            }
            HComboBox {
                implicitWidth: 126
                model: roll.scaleNames
                currentIndex: roll.scaleIndex
                onActivated: (i) => roll.setScale(roll.scaleRoot, i)
                tip: "Scale\nShades the notes that fit together. Minor for dark, major for bright"
            }
            HCheckBox {
                text: "Slide"
                checked: roll.slideMode
                onToggled: roll.slideMode = checked
                tip: "Slide\nNew notes glide from the previous one (808). Double-click a note to toggle."
            }
            Item { implicitWidth: 8; visible: roll.chordNames.length > 0 }
            ToolLabel { text: "Chord"; visible: panel.roomy && roll.chordNames.length > 0 }
            HComboBox {
                visible: roll.chordNames.length > 0
                implicitWidth: 130
                model: ["Chord: off"].concat(roll.chordNames)
                currentIndex: roll.chordMode + 1
                onActivated: (i) => roll.chordMode = i - 1
                tip: "Chord\nOne click writes the whole chord, in the scale"
            }
            HIconButton {
                iconName: "gear"
                tip: "Options\nStay in the scale, show the notes of the other tracks"
                onClicked: options.popup()
                HMenu {
                    id: options
                    T.Action { text: "Only notes of the scale"; checkable: true; checked: roll.snapToScale; onTriggered: roll.snapToScale = checked }
                    T.Action { text: "Show the notes of the other tracks"; checkable: true; checked: roll.ghostNotes; onTriggered: roll.ghostNotes = checked }
                    T.Action { text: "Show the names of the chords"; checkable: true; checked: roll.showChords; onTriggered: roll.showChords = checked }
                }
            }
            PluginButtons { place: "pianoroll" }
            Item { Layout.fillWidth: true }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            PianoRollView { id: roll; anchors.fill: parent; Accessible.role: Accessible.Table; Accessible.name: "Piano roll"; Accessible.description: "Ctrl with left or right: go from note to note. Arrows: move it" }
            CanvasScrollBar { id: vbar; canvas: roll; orientation: Qt.Vertical; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.topMargin: roll.topMargin }
            Playhead { canvas: roll; from: roll.topMargin - 11 }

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
        CanvasFooter { Layout.fillWidth: true; canvas: roll }
        VelocityView {
            roll: roll
            Layout.fillWidth: true
            Layout.preferredHeight: 76
            visible: roll.hasClip
        }
    }
}
