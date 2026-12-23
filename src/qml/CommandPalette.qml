// Command palette (Ctrl+K): search over commands, panels, instruments and templates
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

T.Popup {
    id: palette
    property var workspace
    property var commands: []
    property var results: []
    signal homeRequested()

    width: 580
    height: 440
    modal: true
    focus: true
    padding: 14
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside

    PaletteSearch { id: matching }
    function build() {
        const ws = workspace
        const c = []
        // words: others that somebody could look for
        const add = (title, category, shortcut, run, words) => c.push({ title, category, shortcut, run, words: words || "" })
        add("New project…", "Project", Shortcuts.keys.newProject, () => Studio.newProjectRequested())
        add("Projects…", "Project", Shortcuts.keys.projects, () => palette.homeRequested())
        add("Open file…", "Project", Shortcuts.keys.openFile, () => Studio.openFileDialog())
        add("Save", "Project", Shortcuts.keys.save, () => Studio.save())
        add("Save as new project…", "Project", Shortcuts.keys.saveAs, () => Studio.saveAs())
        add("Project info…", "Project", Shortcuts.keys.projectInfo, () => Studio.editProjectInfo(""))
        add("Save as a template…", "Project", "", () => ProjectFiles.saveAsTemplate())
        add("Finish the song…", "Mix", "", () => Studio.dialogRequested("finish"), "master mastering loudness LUFS")
        add("Check the mix…", "Mix", "", () => { if (Mixes.check()) Studio.dialogRequested("mixCheck") }, "clipping problems")
        add("Rough mix", "Mix", "", () => Mixes.rough(), "balance levels volume automatic")
        add("Find missing sounds…", "Project", "", () => Studio.dialogRequested("missingSounds"))
        add("Versions…", "Project", "", () => Studio.showVersions(), "backup restore older")
        add("Export (WAV / FLAC / MP3 / stems)…", "Project", Shortcuts.keys.export, () => Studio.showExport(), "render bounce audio file share")
        add("Letters that play: an octave lower", "Transport", Shortcuts.keys.octaveDown, () => Studio.shiftKeys(-1))
        add("Letters that play: an octave higher", "Transport", Shortcuts.keys.octaveUp, () => Studio.shiftKeys(1))
        add("Play only the notes of the scale, by hand", "Transport", "", () => Studio.playInScale = !Studio.playInScale)
        add("Loop the selected clips", "Transport", Shortcuts.keys.loopSelection, () => Studio.loopSelection())
        add("Go to the next part of the song", "Transport", Shortcuts.keys.nextPart, () => Studio.goTo("next"))
        add("Go to the previous part of the song", "Transport", Shortcuts.keys.previousPart, () => Studio.goTo("previous"))
        add("Hear every track (no mute, no solo)", "Mixer", Shortcuts.keys.clearMutes, () => Studio.clearMutes(), "unmute")
        add("Undo", "Edit", Shortcuts.keys.undo, () => Studio.undo(), "back cancel")
        add("Redo", "Edit", Shortcuts.keys.redo, () => Studio.redo())
        add("History…", "Edit", Shortcuts.keys.history, () => Studio.dialogRequested("history"), "undo list")
        add("Settings…", "Edit", Shortcuts.keys.settings, () => Studio.showSettings(), "preferences options audio device latency buffer MIDI language")
        add(Account.connected ? "Halfstar account: " + Account.name : "Sign in with Halfstar…", "Edit", "", () => Studio.dialogRequested("account"))
        add("Play / pause", "Transport", Shortcuts.keys.play, () => Studio.togglePlay())
        add("Stop", "Transport", Shortcuts.keys.stop, () => Studio.stop())
        add("Loop playback", "Transport", Shortcuts.keys.loop, () => Studio.setLooping(!Studio.looping), "repeat cycle")
        add("Write automation", "Transport", Shortcuts.keys.write, () => Studio.setWriting(!Studio.writing))
        add("Try another mix (keeps this one)", "Mixer", "", () => Mixes.add())
        if (Mixes.list.length > 1) add("Go to the next mix", "Mixer", "", () => Mixes.next())
        add("Tempo…", "Transport", "", () => Studio.dialogRequested("tempo"), "BPM speed")
        add("Record", "Transport", Shortcuts.keys.record, () => Studio.setRecordArmed(!Studio.recordArmed), "microphone voice arm")
        add("Capture what I just played", "Transport", Shortcuts.keys.capture, () => Studio.capture(), "record MIDI keyboard")
        add("Go to the beginning", "Transport", Shortcuts.keys.start, () => Studio.goTo("start"), "start rewind")
        add("Go to the end", "Transport", Shortcuts.keys.end, () => Studio.goTo("end"))
        add("Add a track…", "Edit", "", () => Studio.addTrack(), "new instrument audio bus drums")
        add("Rename track…", "Edit", Shortcuts.keys.renameTrack, () => Studio.renameTrack(), "name")
        add("Group track", "Edit", Shortcuts.keys.group, () => Studio.groupTrack(), "folder bus")
        add("Search sounds and instruments", "Window", Shortcuts.keys.search, () => ws.searchBrowser(), "find samples browser")
        add("Metronome", "Transport", Shortcuts.keys.metronome, () => Studio.setMetronome(!Studio.metronome), "click count")
        add("Browser", "Window", Shortcuts.keys.browser, () => ws.toggleBrowser(), "sounds samples files library")
        for (const v of Plugins.views("tab")) add(v.title, "Window", "", () => ws.showPanel(v.key))
        add("Arrangement", "Window", Shortcuts.keys.arrangement, () => ws.showPanel("arrangement"), "timeline song clips playlist")
        add("Sequencer", "Window", Shortcuts.keys.sequencer, () => ws.showPanel("sequencer"), "drums steps beat")
        add("Piano roll", "Window", Shortcuts.keys.pianoroll, () => ws.showPanel("pianoroll"), "notes melody MIDI")
        add("Mixer", "Window", Shortcuts.keys.mixer, () => ws.showPanel("mixer"), "volume effects faders sends")
        add("Control: macros, LFOs, MIDI controllers", "Window", Shortcuts.keys.control, () => ws.showPanel("control"), "automation modulation")
        add("Reset layout", "Window", "", () => ws.resetLayout())
        add("Dark appearance", "Window", "", () => Studio.setAppearance("Dark"), "theme colour color night")
        add("Light appearance", "Window", "", () => Studio.setAppearance("Light"), "theme colour color day")
        add("Appearance follows the system", "Window", "", () => Studio.setAppearance("System"))
        add("Plugins…", "Tools", Shortcuts.keys.plugins, () => Studio.showPlugins(), "VST effects instruments extensions")
        add("Community packs and plugins…", "Tools", "", () => Studio.communityRequested(), "download sounds shop")
        add("Back up the project online…", "Project", "", () => Studio.shareRequested("", ""), "cloud share send")
        for (const m of Plugins.menu()) add(m.text, "Plugins", "", () => m.action >= 0 ? Plugins.run(m.action) : Plugins.optionsRequested(m.plugin))
        add("Guided tour: your first song", "Help", "", () => Guide.start())
        add("Getting started and shortcuts", "Help", Shortcuts.keys.help, () => Studio.showGettingStarted(), "keys keyboard help hotkeys")
        add("Documentation", "Help", "", () => Studio.openUrl("https://halfstarnetwork.github.io/Halfstar-Studio/"))
        add("About Halfstar Studio", "Help", "", () => Studio.showAbout())
        for (const t of Studio.instrumentTracks())
            add("Open instrument: " + t.name, "Instruments", "", () => Studio.openInstrument(t.id))
        for (const t of Studio.templates())
            if (t.id) add("New project from template: " + t.name, "Templates", "", () => Studio.createProject(t.name, t.id))
        commands = c
    }
    function filter(text) {
        const r = []
        commands.forEach((c, i) => {
            const s = text.trim() === "" ? 0 : matching.score(c.title, c.words + " " + c.category, text)
            if (s >= 0) r.push({ s, i, c })
        })
        r.sort((a, b) => (b.s - a.s) || (a.i - b.i))
        results = r.map(x => x.c)
        list.currentIndex = results.length ? 0 : -1
    }
    function run(i) {
        if (i < 0 || i >= results.length) return
        const f = results[i].run
        close()
        Qt.callLater(f)
    }
    onAboutToShow: { build(); search.text = ""; filter("") }
    onOpened: search.forceActiveFocus()

    background: Item {
        Rectangle { anchors.fill: parent; anchors.margins: -1; anchors.topMargin: 2; anchors.bottomMargin: -6; radius: 16; color: Qt.rgba(0, 0, 0, 0.18) }
        Rectangle { anchors.fill: parent; radius: 14; color: Theme.menu; border.width: 1; border.color: Theme.border }
    }

    contentItem: ColumnLayout {
        spacing: 8
        HTextField {
            id: search
            Layout.fillWidth: true
            implicitHeight: 38
            placeholderText: "Search commands, panels, instruments, templates…"
            font.pointSize: Theme.fontSize + 1.5
            onTextChanged: palette.filter(text)
            Keys.onDownPressed: list.currentIndex = Math.min(list.count - 1, list.currentIndex + 1)
            Keys.onUpPressed: list.currentIndex = Math.max(0, list.currentIndex - 1)
            Keys.onReturnPressed: palette.run(list.currentIndex)
            Keys.onEnterPressed: palette.run(list.currentIndex)
        }
        HListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: palette.results
            highlightMoveDuration: 0
            delegate: Rectangle {
                width: list.width
                height: 34
                radius: 7
                color: list.currentIndex === index ? Theme.accent : (rowHover.hovered ? Theme.hover : "transparent")
                HoverHandler { id: rowHover }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    Text {
                        Layout.fillWidth: true
                        text: modelData.title
                        elide: Text.ElideRight
                        color: list.currentIndex === index ? "#ffffff" : Theme.text
                        font.family: Theme.fontFamily
                        font.pointSize: Theme.fontSize
                    }
                    Text {
                        text: modelData.shortcut || modelData.category
                        color: list.currentIndex === index ? Qt.rgba(1, 1, 1, 0.8) : Theme.textDim
                        font.family: Theme.fontFamily
                        font.pointSize: Theme.fontSize - 1
                    }
                }
                MouseArea { anchors.fill: parent; onClicked: palette.run(index) }
            }
            Text {
                anchors.centerIn: parent
                visible: list.count === 0
                text: "Nothing matches."
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize
            }
        }
        Text {
            text: "↑↓ to navigate · Enter to run · Esc to close"
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize - 1
        }
    }
}
