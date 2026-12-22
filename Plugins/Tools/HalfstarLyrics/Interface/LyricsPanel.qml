// The Lyrics tab: the words of the song, to write or to sing
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core
import Halfstar.Lyrics

Rectangle {
    id: panel
    color: Theme.panel
    property int page: 0            // 0 write, 1 sing, 2 the sheet
    readonly property bool singing: page === 1
    readonly property bool writing: page === 0
    property bool rhymes: String(Prefs.value("lyrics/rhymes", true)) !== "false"
    function setRhymes(on) { rhymes = on; Prefs.setValue("lyrics/rhymes", on) }
    readonly property bool roomy: width > 900

    function time(line) {       // -1: from the first line that has no time
        page = 1
        Lyrics.startTiming(line)
        prompter.forceActiveFocus()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Toolbar {
            Layout.fillWidth: true
            FilterChip { implicitHeight: 28; text: "Write"; checked: panel.writing; onClicked: { Lyrics.stopTiming(); panel.page = 0; editor.focusText() } tip: "Write\nThe words, with the syllables and the rhymes of each line" }
            FilterChip { implicitHeight: 28; text: "Sing"; checked: panel.singing; onClicked: { panel.page = 1; prompter.forceActiveFocus() } tip: "Sing\nThe words in large letters, that follow the song" }
            FilterChip { implicitHeight: 28; text: "Sheet"; checked: panel.page === 2; onClicked: { Lyrics.stopTiming(); Lyrics.finish(); panel.page = 2 } tip: "Sheet\nThe words on paper with the chords of the song over them, to print or to play from" }
            Item { implicitWidth: 6 }
            HCheckBox { visible: panel.page === 2; text: "Chords"; checked: sheet.view.chords; onToggled: sheet.view.chords = checked; tip: "Chords\nFound in what the tracks play, over the words that are timed" }
            ToolLabel { visible: panel.page === 2 && sheet.view.chords; text: "Capo" }
            HComboBox {
                visible: panel.page === 2 && sheet.view.chords
                implicitWidth: 92
                model: ["None", "1", "2", "3", "4", "5", "6", "7", "8", "9"]
                currentIndex: sheet.view.capo
                onActivated: (i) => sheet.view.capo = i
                tip: "Capo\nFor guitarists: the chords are written as they are played with a capo on this fret"
            }

            HButton {
                visible: panel.writing
                text: "Add a part"
                iconName: "plus"
                onClicked: parts.popup(this, 0, height + 4)
                tip: parts.visible ? "" : "Add a part\nA heading such as [Chorus], where the cursor is"
                HMenu {
                    id: parts
                    Repeater { model: Lyrics.partNames; HMenuItem { text: modelData; onTriggered: editor.addPart(modelData) } }
                }
            }
            HButton {
                visible: !Lyrics.timing && panel.page !== 2
                enabled: Lyrics.sung > 0
                text: "Time the lines"
                iconName: "clock"
                onClicked: panel.time(-1)
                tip: "Time the lines\nThe song plays: press Enter when each line begins. Lines that have a time already are left alone"
            }
            HButton {
                visible: Lyrics.hasSections && !Lyrics.timing && panel.roomy && panel.page !== 2
                enabled: Lyrics.sung > 0
                text: "Place on the sections"
                iconName: "song"
                onClicked: Lyrics.placeOnSections()
                tip: "Place on the sections\nShares the bars of each section of the Arrangement between the lines under the same heading: [Chorus] on the Chorus"
            }
            Item { Layout.fillWidth: true }

            HIconButton {
                visible: panel.writing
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
            ToolLabel { visible: panel.writing && panel.roomy; text: "Language" }
            HComboBox {
                visible: panel.writing
                implicitWidth: 92
                model: Lyrics.languages
                currentIndex: Lyrics.language
                onActivated: (i) => Lyrics.setLanguage(i)
                tip: "Language of the words\nTo count the syllables and find the rhymes. Auto recognizes it"
            }
            HIconButton {
                iconName: "save"
                tip: files.visible ? "" : "Files\nOpen lyrics, save them for a player, a video or a friend"
                onClicked: files.popup(this, 0, height + 4)
                HMenu {
                    id: files
                    HMenuItem { text: "Open… (text, LRC, ChordPro)"; onTriggered: Lyrics.importFile() }
                    HMenuSeparator {}
                    HMenuItem { text: "Save as text…"; enabled: !Lyrics.empty; onTriggered: Lyrics.exportFile("txt") }
                    HMenuItem { text: "Save as LRC, for players…"; enabled: !Lyrics.empty; onTriggered: Lyrics.exportFile("lrc") }
                    HMenuItem { text: "Save as subtitles (SRT)…"; enabled: !Lyrics.empty; onTriggered: Lyrics.exportFile("srt") }
                    HMenuSeparator {}
                    HMenuItem { text: "Save the sheet as PDF…"; enabled: !Lyrics.empty; onTriggered: { panel.page = 2; sheet.view.save("pdf") } }
                    HMenuItem { text: "Save as ChordPro, with the chords…"; enabled: !Lyrics.empty; onTriggered: { panel.page = 2; sheet.view.save("cho") } }
                    HMenuSeparator {}
                    HMenuItem { text: "Copy all"; enabled: !Lyrics.empty; onTriggered: Lyrics.copyAll() }
                }
            }
        }

        LyricsEditor { id: editor; visible: panel.writing; showRhymes: panel.rhymes; onTimeFrom: (line) => panel.time(line); onRhymesHidden: panel.setRhymes(false); Layout.fillWidth: true; Layout.fillHeight: true }
        LyricsSheet { id: sheet; visible: panel.page === 2; Layout.fillWidth: true; Layout.fillHeight: true }
        LyricsPrompter { id: prompter; visible: panel.singing; Layout.fillWidth: true; Layout.fillHeight: true; onDone: { panel.page = 0; editor.focusText() } }
    }

    onVisibleChanged: if (!visible) { Lyrics.stopTiming(); Lyrics.finish() }
}
