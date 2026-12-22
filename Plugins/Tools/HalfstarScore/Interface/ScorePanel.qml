// The score: tools above, sheets of paper below
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core
import Halfstar.Score

Rectangle {
    id: panel
    color: Theme.panel
    onVisibleChanged: if (visible) score.forceActiveFocus()     // its keys work at once
    readonly property bool roomy: width > 1180

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Toolbar {
            Layout.fillWidth: true
            Text {
                text: score.headerText
                color: Theme.text
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize + 0.5
                font.weight: Font.DemiBold
                Layout.maximumWidth: 150
                elide: Text.ElideRight
            }
            SectionBar { visible: !score.wholeSong }
            HComboBox {
                implicitWidth: 118
                model: ["The section", "Whole song"]
                currentIndex: score.wholeSong ? 1 : 0
                onActivated: (i) => score.wholeSong = i === 1
                tip: "What is shown\nThe section of the Sequencer, or the song from its first bar"
            }
            HComboBox {
                implicitWidth: 118
                model: ["This track", "All tracks"]
                currentIndex: score.allTracks ? 1 : 0
                onActivated: (i) => score.allTracks = i === 1
                tip: "Tracks\nThe selected track alone, or the full score of the song"
            }
            HComboBox {
                visible: !score.allTracks
                implicitWidth: 118
                model: ["Clef: auto", "Treble", "Bass", "Piano"]
                currentIndex: score.staves
                onActivated: (i) => score.staves = i
                tip: "Clef\nTreble for high notes, bass for low ones, Piano for both hands. Auto chooses from the notes"
            }
            Item { Layout.fillWidth: true }
            ToolLabel { text: "Key"; visible: panel.roomy }
            HComboBox { implicitWidth: 64; model: score.rootNames; currentIndex: score.scaleRoot; onActivated: (i) => score.setScale(i, score.scaleIndex); tip: "Root note\nThe note the song feels at home on" }
            HComboBox { implicitWidth: 126; model: score.scaleNames; currentIndex: score.scaleIndex; onActivated: (i) => score.setScale(score.scaleRoot, i); tip: "Key\nWrites its sharps or flats at the beginning of each line" }
            HIconButton { iconName: "gear"; tip: "Show\nNames of the chords, sections of the song, names of the notes"; onClicked: score.showViewMenu() }
            HIconButton { iconName: "save"; tip: "Print and exchange\nPDF, MusicXML for MuseScore, Sibelius, Dorico…"; onClicked: score.showFileMenu() }
        }
        Toolbar {
            Layout.fillWidth: true
            Repeater {
                model: [[1, 0xE1D2, "Whole note"], [2, 0xE1D3, "Half note"], [4, 0xE1D5, "Quarter note"], [8, 0xE1D7, "Eighth note"], [16, 0xE1D9, "Sixteenth note"], [32, 0xE1DB, "Thirty-second note"]]
                ScoreButton {
                    sign: modelData[1]
                    checked: score.duration === modelData[0]
                    tip: modelData[2] + "\nLength of the notes you write, or of those that are selected"
                    onClicked: score.duration = modelData[0]
                }
            }
            ScoreButton { sign: 0xE1E7; signSize: 7; checked: score.dotted; tip: "Dotted\nHalf as long again"; onClicked: score.dotted = !score.dotted }
            ScoreButton { sign: 0xE883; signSize: 7; checked: score.triplet; tip: "Triplet\nThree in the time of two"; onClicked: score.triplet = !score.triplet }
            Rectangle { implicitWidth: 1; implicitHeight: 22; color: Theme.border }
            Repeater {
                model: [[1, 0xE262, "Sharp"], [2, 0xE260, "Flat"], [3, 0xE261, "Natural"]]
                ScoreButton { sign: modelData[1]; signSize: 6; checked: score.accidental === modelData[0]; tip: modelData[2] + "\nFor the next note, or for those that are selected"; onClicked: score.accidental = modelData[0] }
            }
            Rectangle { implicitWidth: 1; implicitHeight: 22; color: Theme.border }
            Repeater {
                model: [[0.2, 0xE52B, "Very soft"], [0.35, 0xE520, "Soft"], [0.5, 0xE52C, "Rather soft"], [0.65, 0xE52D, "Rather loud"], [0.8, 0xE522, "Loud"], [0.92, 0xE52F, "Very loud"]]
                ScoreButton { sign: modelData[1]; signSize: 5; implicitWidth: 34; enabled: score.selected > 0; opacity: enabled ? 1 : 0.4; tip: modelData[2] + "\nHow loud the selected notes are"; onClicked: score.setLoudness(modelData[0]) }
            }
            Repeater {
                model: [[1, 0xE4A2, "Staccato", "Short: half of its length is heard"], [2, 0xE4A0, "Accent", "A little louder than the others"], [4, 0xE4A4, "Tenuto", "Held for all its length: a sign for the players"]]
                ScoreButton { sign: modelData[1]; signSize: 7; enabled: score.selected > 0; opacity: enabled ? 1 : 0.4; checked: (score.marks & modelData[0]) !== 0; tip: modelData[2] + "\n" + modelData[3]; onClicked: score.toggleMark(modelData[0]) }
            }
            ScoreButton { sign: 1; signSize: 7; enabled: score.selected > 0; opacity: enabled ? 1 : 0.4; checked: (score.marks & 8) !== 0; tip: "Slur (S)\nThe selected notes in one breath: each lasts until the next one"; onClicked: score.slur() }
            Repeater {
                model: [[2, 1, "Louder and louder", "The selected notes swell, from the first to the last"], [3, -1, "Softer and softer", "The selected notes fade, from the first to the last"]]
                ScoreButton { sign: modelData[0]; signSize: 7; enabled: score.selected > 1; opacity: enabled ? 1 : 0.4; tip: modelData[2] + "\n" + modelData[3]; onClicked: score.swell(modelData[1]) }
            }
            Rectangle { implicitWidth: 1; implicitHeight: 22; color: Theme.border }
            HCheckBox {
                text: "Keyboard"
                checked: score.keyboard
                onToggled: score.keyboard = checked
                tip: "Write with the keyboard (Enter)\nA to G write notes, or play them on a MIDI keyboard. Shift adds to the chord, R is a rest, 1 to 6 the length, . a dot, T a triplet, + − = the accidentals, the arrows move, Backspace goes back"
            }
            Item { Layout.fillWidth: true }
            ToolLabel { text: "Shortest"; visible: panel.roomy }
            HComboBox {
                implicitWidth: 78
                model: ["1/8", "1/16", "1/32"]
                currentIndex: score.smallest
                onActivated: (i) => score.smallest = i
                tip: "Shortest value\nNotes that were played are written on this grid: longer is easier to read. The sound does not change"
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            ScoreView { id: score; anchors.fill: parent }
            Rectangle { x: score.cursor.x; y: score.cursor.y; width: score.cursor.width; height: score.cursor.height; visible: height > 0; color: "#d63e5a"; opacity: 0.75 }
            CanvasScrollBar { canvas: score; orientation: Qt.Vertical; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom }
            Rectangle {
                anchors.fill: parent
                visible: !score.hasInstrument
                color: Theme.panel
                Column {
                    anchors.centerIn: parent
                    spacing: 14
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        horizontalAlignment: Text.AlignHCenter
                        text: "No notes on this track.\nPick an instrument in the Sequencer, or show all the tracks."
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pointSize: Theme.fontSize
                    }
                    HButton { anchors.horizontalCenter: parent.horizontalCenter; primary: true; text: "Open the Sequencer"; onClicked: Studio.panelRequested("sequencer") }
                }
            }
        }
        CanvasFooter { Layout.fillWidth: true; canvas: score }
    }
}
