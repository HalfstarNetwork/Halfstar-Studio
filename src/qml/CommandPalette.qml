// Command palette (Ctrl+K): fuzzy search over commands, panels, instruments and templates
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

    // Subsequence match with a bonus for word starts; -1 when there is no match
    function score(text, query) {
        if (!query) return 0
        const t = text.toLowerCase(), q = query.toLowerCase()
        const at = t.indexOf(q)
        if (at >= 0) return 1000 - at
        let s = 0, ti = 0
        for (const c of q) {
            const f = t.indexOf(c, ti)
            if (f < 0) return -1
            s += (f === 0 || t[f - 1] === " ") ? 20 : 5
            s -= (f - ti)
            ti = f + 1
        }
        return s
    }
    function build() {
        const ws = workspace
        const c = []
        const add = (title, category, shortcut, run) => c.push({ title, category, shortcut, run })
        add("New project…", "Project", Shortcuts.keys.newProject, () => Studio.newProjectRequested())
        add("Projects…", "Project", Shortcuts.keys.projects, () => palette.homeRequested())
        add("Open file…", "Project", Shortcuts.keys.openFile, () => Studio.openFileDialog())
        add("Save", "Project", Shortcuts.keys.save, () => Studio.save())
        add("Save as new project…", "Project", Shortcuts.keys.saveAs, () => Studio.saveAs())
        add("Project info…", "Project", Shortcuts.keys.projectInfo, () => Studio.editProjectInfo(""))
        add("Save as a template…", "Project", "", () => ProjectFiles.saveAsTemplate())
        add("Finish the song…", "Mix", "", () => Studio.dialogRequested("finish"))
        add("Check the mix…", "Mix", "", () => { if (Mixes.check()) Studio.dialogRequested("mixCheck") })
        add("Rough mix", "Mix", "", () => Mixes.rough())
        add("Find missing sounds…", "Project", "", () => Studio.dialogRequested("missingSounds"))
        add("Versions…", "Project", "", () => Studio.showVersions())
        add("Export (WAV / FLAC / MP3 / stems)…", "Project", Shortcuts.keys.export, () => Studio.showExport())
        add("Letters that play: an octave lower", "Transport", Shortcuts.keys.octaveDown, () => Studio.shiftKeys(-1))
        add("Letters that play: an octave higher", "Transport", Shortcuts.keys.octaveUp, () => Studio.shiftKeys(1))
        add("Play only the notes of the scale, by hand", "Transport", "", () => Studio.playInScale = !Studio.playInScale)
        add("Loop the selected clips", "Transport", Shortcuts.keys.loopSelection, () => Studio.loopSelection())
        add("Go to the next part of the song", "Transport", Shortcuts.keys.nextPart, () => Studio.goTo("next"))
        add("Go to the previous part of the song", "Transport", Shortcuts.keys.previousPart, () => Studio.goTo("previous"))
        add("Hear every track (no mute, no solo)", "Mixer", Shortcuts.keys.clearMutes, () => Studio.clearMutes())
        add("Undo", "Edit", Shortcuts.keys.undo, () => Studio.undo())
        add("Redo", "Edit", Shortcuts.keys.redo, () => Studio.redo())
        add("History…", "Edit", Shortcuts.keys.history, () => Studio.dialogRequested("history"))
        add("Settings…", "Edit", Shortcuts.keys.settings, () => Studio.showSettings())
        add(Account.connected ? "Halfstar account: " + Account.name : "Sign in with Halfstar…", "Edit", "", () => Studio.dialogRequested("account"))
        add("Play / pause", "Transport", Shortcuts.keys.play, () => Studio.togglePlay())
        add("Stop", "Transport", Shortcuts.keys.stop, () => Studio.stop())
        add("Loop playback", "Transport", Shortcuts.keys.loop, () => Studio.setLooping(!Studio.looping))
        add("Write automation", "Transport", Shortcuts.keys.write, () => Studio.setWriting(!Studio.writing))
        add("Try another mix (keeps this one)", "Mixer", "", () => Mixes.add())
        if (Mixes.list.length > 1) add("Go to the next mix", "Mixer", "", () => Mixes.next())
        add("Metronome", "Transport", Shortcuts.keys.metronome, () => Studio.setMetronome(!Studio.metronome))
        add("Browser", "Window", Shortcuts.keys.browser, () => ws.toggleBrowser())
        for (const v of Plugins.views("tab")) add(v.title, "Window", "", () => ws.showPanel(v.key))
        add("Arrangement", "Window", Shortcuts.keys.arrangement, () => ws.showPanel("arrangement"))
        add("Sequencer", "Window", Shortcuts.keys.sequencer, () => ws.showPanel("sequencer"))
        add("Piano roll", "Window", Shortcuts.keys.pianoroll, () => ws.showPanel("pianoroll"))
        add("Mixer", "Window", Shortcuts.keys.mixer, () => ws.showPanel("mixer"))
        add("Control: macros, LFOs, MIDI controllers", "Window", Shortcuts.keys.control, () => ws.showPanel("control"))
        add("Reset layout", "Window", "", () => ws.resetLayout())
        add("Dark appearance", "Window", "", () => Studio.setAppearance("Dark"))
        add("Light appearance", "Window", "", () => Studio.setAppearance("Light"))
        add("Appearance follows the system", "Window", "", () => Studio.setAppearance("System"))
        add("Plugins…", "Tools", Shortcuts.keys.plugins, () => Studio.showPlugins())
        add("Community packs and plugins…", "Tools", "", () => Studio.communityRequested())
        add("Back up the project online…", "Project", "", () => Studio.shareRequested("", ""))
        for (const m of Plugins.menu()) add(m.text, "Plugins", "", () => m.action >= 0 ? Plugins.run(m.action) : Plugins.optionsRequested(m.plugin))
        add("Guided tour: your first song", "Help", "", () => Guide.start())
        add("Getting started and shortcuts", "Help", Shortcuts.keys.help, () => Studio.showGettingStarted())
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
            const s = score(c.title + " " + c.category, text)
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
