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
        add("New project…", "Project", "Ctrl+N", () => Studio.newProjectRequested())
        add("Projects…", "Project", "Ctrl+Shift+O", () => palette.homeRequested())
        add("Open file…", "Project", "Ctrl+O", () => Studio.openFileDialog())
        add("Save", "Project", "Ctrl+S", () => Studio.save())
        add("Save as new project…", "Project", "Ctrl+Shift+S", () => Studio.saveAs())
        add("Project info…", "Project", "Ctrl+I", () => Studio.editProjectInfo(""))
        add("Save as a template…", "Project", "", () => ProjectFiles.saveAsTemplate())
        add("Find missing sounds…", "Project", "", () => Studio.dialogRequested("missingSounds"))
        add("Versions…", "Project", "", () => Studio.showVersions())
        add("Export (WAV / MP3 / stems)…", "Project", "Ctrl+E", () => Studio.showExport())
        add("Undo", "Edit", "Ctrl+Z", () => Studio.undo())
        add("Redo", "Edit", "Ctrl+Y", () => Studio.redo())
        add("Settings…", "Edit", "Ctrl+,", () => Studio.showSettings())
        add("Play / pause", "Transport", "Space", () => Studio.togglePlay())
        add("Stop", "Transport", "", () => Studio.stop())
        add("Loop playback", "Transport", "", () => Studio.setLooping(!Studio.looping))
        add("Metronome", "Transport", "", () => Studio.setMetronome(!Studio.metronome))
        add("Browser", "Window", "F8", () => ws.toggleBrowser())
        add("Arrangement", "Window", "F5", () => ws.showPanel("arrangement"))
        add("Sequencer", "Window", "F6", () => ws.showPanel("sequencer"))
        add("Piano roll", "Window", "F7", () => ws.showPanel("pianoroll"))
        add("Mixer", "Window", "F9", () => ws.showPanel("mixer"))
        add("Reset layout", "Window", "", () => ws.resetLayout())
        add("Dark appearance", "Window", "", () => Studio.setAppearance("Dark"))
        add("Light appearance", "Window", "", () => Studio.setAppearance("Light"))
        add("Appearance follows the system", "Window", "", () => Studio.setAppearance("System"))
        add("Plugins…", "Tools", "Ctrl+Shift+P", () => Studio.showPlugins())
        add("Community packs and plugins…", "Tools", "", () => Studio.communityRequested())
        add("Back up the project online…", "Project", "", () => Studio.shareRequested("", ""))
        for (const m of Plugins.menu()) add(m.text, "Plugins", "", () => m.action >= 0 ? Plugins.run(m.action) : Plugins.optionsRequested(m.plugin))
        add("Getting started and shortcuts", "Help", "F1", () => Studio.showGettingStarted())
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
