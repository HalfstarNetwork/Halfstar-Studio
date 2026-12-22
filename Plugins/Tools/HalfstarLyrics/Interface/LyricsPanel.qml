// The Lyrics tab: the words of the song, to write or to sing
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core
import Halfstar.Lyrics

Rectangle {
    id: panel
    color: Theme.panel
    property bool singing: false
    property bool rhymes: String(Prefs.value("lyrics/rhymes", true)) !== "false"
    function setRhymes(on) { rhymes = on; Prefs.setValue("lyrics/rhymes", on) }
    readonly property bool roomy: width > 900

    function time(line) {       // -1: from the first line that has no time
        singing = true
        Lyrics.startTiming(line)
        prompter.forceActiveFocus()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Toolbar {
            Layout.fillWidth: true
            FilterChip { implicitHeight: 28; text: "Write"; checked: !panel.singing; onClicked: { Lyrics.stopTiming(); panel.singing = false; editor.focusText() } tip: "Write\nThe words, with the syllables and the rhymes of each line" }
            FilterChip { implicitHeight: 28; text: "Sing"; checked: panel.singing; onClicked: { panel.singing = true; prompter.forceActiveFocus() } tip: "Sing\nThe words in large letters, that follow the song" }
            Item { implicitWidth: 6 }

            HButton {
                visible: !panel.singing
                text: "Add a part"
                iconName: "plus"
                onClicked: parts.popup(this, 0, height + 4)
                tip: "Add a part\nA heading such as [Chorus], where the cursor is"
                HMenu {
                    id: parts
                    Repeater { model: Lyrics.partNames; HMenuItem { text: modelData; onTriggered: editor.addPart(modelData) } }
                }
            }
            HButton {
                visible: !Lyrics.timing
                enabled: Lyrics.sung > 0
                text: "Time the lines"
                iconName: "clock"
                onClicked: panel.time(-1)
                tip: "Time the lines\nThe song plays: press Enter when each line begins. Lines that have a time already are left alone"
            }
            HButton {
                visible: Lyrics.hasSections && !Lyrics.timing && panel.roomy
                enabled: Lyrics.sung > 0
                text: "Place on the sections"
                iconName: "song"
                onClicked: Lyrics.placeOnSections()
                tip: "Place on the sections\nShares the bars of each section of the Arrangement between the lines under the same heading: [Chorus] on the Chorus"
            }
            Item { Layout.fillWidth: true }

            HIconButton {
                visible: !panel.singing
                iconName: "search"
                checked: panel.rhymes
                tip: "Rhymes\nWords that rhyme with the one of the cursor, the most common first"
                onClicked: panel.setRhymes(!panel.rhymes)
            }
            HSlider {
                visible: panel.singing
                implicitWidth: 110
                from: 14; to: 54
                value: prompter.size
                onMoved: { prompter.size = value; Prefs.setValue("lyrics/size", value) }
                tip: "Size of the words"
            }
            ToolLabel { visible: !panel.singing && panel.roomy; text: "Language" }
            HComboBox {
                visible: !panel.singing
                implicitWidth: 92
                model: Lyrics.languages
                currentIndex: Lyrics.language
                onActivated: (i) => Lyrics.setLanguage(i)
                tip: "Language of the words\nTo count the syllables and find the rhymes. Auto recognizes it"
            }
            HIconButton {
                iconName: "save"
                tip: "Files\nOpen lyrics, save them for a player, a video or a friend"
                onClicked: files.popup(this, 0, height + 4)
                HMenu {
                    id: files
                    HMenuItem { text: "Open… (text, LRC)"; onTriggered: Lyrics.importFile() }
                    HMenuSeparator {}
                    HMenuItem { text: "Save as text…"; enabled: !Lyrics.empty; onTriggered: Lyrics.exportFile("txt") }
                    HMenuItem { text: "Save as LRC, for players…"; enabled: !Lyrics.empty; onTriggered: Lyrics.exportFile("lrc") }
                    HMenuItem { text: "Save as subtitles (SRT)…"; enabled: !Lyrics.empty; onTriggered: Lyrics.exportFile("srt") }
                    HMenuItem { text: "Copy all"; enabled: !Lyrics.empty; onTriggered: Lyrics.copyAll() }
                }
            }
        }

        LyricsEditor { id: editor; visible: !panel.singing; showRhymes: panel.rhymes; onTimeFrom: (line) => panel.time(line); onRhymesHidden: panel.setRhymes(false); Layout.fillWidth: true; Layout.fillHeight: true }
        LyricsPrompter { id: prompter; visible: panel.singing; Layout.fillWidth: true; Layout.fillHeight: true; onDone: { panel.singing = false; editor.focusText() } }
    }

    onVisibleChanged: if (!visible) { Lyrics.stopTiming(); Lyrics.finish() }
}
