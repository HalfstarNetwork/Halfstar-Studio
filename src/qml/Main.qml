// Halfstar Studio — main window (Qt Quick)
import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import QWindowKit 1.0
import Halfstar.Core

T.ApplicationWindow {
    id: win
    width: 1500
    height: 920
    minimumWidth: 900
    minimumHeight: 560
    visible: false
    title: home.visible ? "Halfstar Studio" : (Studio.projectTitle || "Untitled") + (Studio.modified ? " •" : "") + " — Halfstar Studio"
    color: Theme.window
    font.family: Theme.fontFamily
    font.pointSize: Theme.fontSize

    WindowAgent { id: agent }

    Component.onCompleted: {
        // Frameless window with native resizing, snapping, shadow and rounded corners (QWindowKit)
        agent.setup(win)
        agent.setTitleBar(titleBar)
        agent.setSystemButton(WindowAgent.WindowIcon, titleBar.logoButton)
        agent.setSystemButton(WindowAgent.Minimize, titleBar.minimizeButton)
        agent.setSystemButton(WindowAgent.Maximize, titleBar.maximizeButton)
        agent.setSystemButton(WindowAgent.Close, titleBar.closeButton)
        markInteractive(titleBar)
        // back where it was at the last launch
        Studio.restoreWindowGeometry(win)
        normalGeometry = Qt.rect(win.x, win.y, win.width, win.height)
        if (!Studio.automation && (Prefs.value("window/maximized", false) === true || Prefs.value("window/maximized", false) === "true")) win.showMaximized()
        else win.visible = true
    }
    // size and place of the window when it is neither maximized nor minimized (saved at exit)
    property rect normalGeometry
    function trackGeometry() {
        if (win.visibility === Window.Windowed) normalGeometry = Qt.rect(win.x, win.y, win.width, win.height)
    }
    onXChanged: trackGeometry()
    onYChanged: trackGeometry()
    onWidthChanged: trackGeometry()
    onHeightChanged: trackGeometry()
    // Everything clickable in the title bar takes the clicks; the rest drags the window
    function markInteractive(item) {
        for (let i = 0; i < item.children.length; ++i) {
            const c = item.children[i]
            if (c === titleBar.minimizeButton || c === titleBar.maximizeButton || c === titleBar.closeButton) continue
            // (a T.Button is not a T.AbstractButton for instanceof: each is a QML file of its own)
            if (c instanceof T.AbstractButton || c instanceof T.Button || c instanceof T.MenuBar || c.objectName === "interactive") agent.setHitTestVisible(c, true)
            else markInteractive(c)
        }
    }

    onClosing: (close) => {
        close.accepted = Studio.requestQuit()
        if (!close.accepted) return
        Studio.saveWindowGeometry(win, normalGeometry)
        Qt.callLater(Qt.quit)       // windows of plugins may still be open: they close too
    }

    HintLayer {}

    // Transport (when no text field has the focus). The other shortcuts are in the menus
    Shortcut { sequence: Shortcuts.keys.play; enabled: !home.visible; context: Qt.ApplicationShortcut; onActivated: Studio.togglePlay() }
    Shortcut { sequence: Shortcuts.keys.stop; enabled: !home.visible; context: Qt.ApplicationShortcut; onActivated: Studio.stop() }
    Shortcut { sequence: Shortcuts.keys.record; enabled: !home.visible; context: Qt.ApplicationShortcut; onActivated: Studio.setRecordArmed(!Studio.recordArmed) }
    Shortcut { sequence: Shortcuts.keys.loop; enabled: !home.visible; context: Qt.ApplicationShortcut; onActivated: Studio.setLooping(!Studio.looping) }
    Shortcut { sequence: Shortcuts.keys.write; enabled: !home.visible; context: Qt.ApplicationShortcut; onActivated: Studio.setWriting(!Studio.writing) }
    Shortcut { sequence: Shortcuts.keys.metronome; enabled: !home.visible; context: Qt.ApplicationShortcut; onActivated: Studio.setMetronome(!Studio.metronome) }
    Shortcut { sequence: Shortcuts.keys.start; context: Qt.ApplicationShortcut; onActivated: Studio.goTo("start") }
    Shortcut { sequence: Shortcuts.keys.end; context: Qt.ApplicationShortcut; onActivated: Studio.goTo("end") }
    Shortcut { sequence: Shortcuts.keys.previousPart; context: Qt.ApplicationShortcut; onActivated: Studio.goTo("previous") }
    Shortcut { sequence: Shortcuts.keys.nextPart; context: Qt.ApplicationShortcut; onActivated: Studio.goTo("next") }
    Shortcut { sequence: Shortcuts.keys.loopSelection; context: Qt.ApplicationShortcut; onActivated: Studio.loopSelection() }
    Shortcut { sequence: Shortcuts.keys.octaveDown; context: Qt.ApplicationShortcut; onActivated: Studio.shiftKeys(-1) }
    Shortcut { sequence: Shortcuts.keys.octaveUp; context: Qt.ApplicationShortcut; onActivated: Studio.shiftKeys(1) }
    Shortcut { sequence: Shortcuts.keys.tap; enabled: !home.visible; context: Qt.ApplicationShortcut; autoRepeat: false; onActivated: Studio.tapTempo() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TitleBar {
            id: titleBar
            Layout.fillWidth: true
            window: win
            workspace: workspace
            home: home.visible
            canReturn: home.canReturn
            onReturnClicked: home.closeRequested()
            onHomeClicked: { home.entered = true; home.showProjects() }
            onSearchClicked: palette.open()
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Workspace {
                id: workspace
                anchors.fill: parent
                window: win
                focus: true
                visible: !home.visible
                enabled: !home.visible     // keys must not reach the editors behind the welcome screen
                // computer-keyboard piano: keys that no control took
                Keys.onPressed: (e) => { if (!(e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) && Studio.pianoKey(e.key, e.nativeScanCode, true, e.isAutoRepeat)) e.accepted = true }
                Keys.onReleased: (e) => { if (!(e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) && Studio.pianoKey(e.key, e.nativeScanCode, false, e.isAutoRepeat)) e.accepted = true }
            }
            GuideCard { visible: Guide.step >= 0 && !home.visible }
            Home {
                id: home
                anchors.fill: parent
                visible: false
                onCloseRequested: { visible = false; workspace.forceActiveFocus() }
            }
        }

        StatusBar { visible: !home.visible; Layout.fillWidth: true }
    }

    Connections {
        target: Studio
        function onHomeRequested() { home.showProjects() }
        function onNewProjectRequested() { home.page = 1; home.visible = true }
        function onProjectOpened() { home.visible = false; workspace.forceActiveFocus() }
        function onPaletteRequested() { palette.open() }
        function onProjectInfoRequested(path) { projectInfoDialog.edit(path) }
        function onDialogRequested(name) {
            if (name === "projectInfo") { projectInfoDialog.edit(""); return }
            const d = { "export": exportDialog, "settings": settingsDialog, "sponsor": sponsorDialog,
                        "gettingStarted": gettingStarted, "about": aboutDialog, "plugins": pluginsDialog, "versions": versionsDialog, "missingSounds": missingSounds, "mixCheck": mixCheck, "finish": finishDialog, "history": historyDialog, "account": titleBar.accountMenu }[name]
            if (d) d.open()
        }
    }

    CommandPalette {
        id: palette
        workspace: workspace
        x: (win.width - width) / 2
        y: 90
        onHomeRequested: { home.entered = true; home.showProjects() }
    }
    ExportDialog { id: exportDialog }
    SettingsDialog { id: settingsDialog }
    SponsorDialog { id: sponsorDialog }
    PluginsDialog { id: pluginsDialog }
    PluginOptionsDialog { id: pluginOptions }
    ShareDialog { id: shareDialog }
    Connections { target: Plugins; function onOptionsRequested(plugin) { pluginOptions.show(plugin) } }
    Connections {
        target: Studio
        function onShareRequested(file, title) { if (file === "") shareDialog.shareProject(); else shareDialog.shareFile(file, title) }
        function onCommunityRequested() { pluginsDialog.showCommunity() }
    }
    // Windows drawn by plugins
    Item {
        Component.onCompleted: {
            for (const v of Plugins.views("window")) {
                const c = Qt.createComponent(v.file)
                if (c.status === Component.Ready) c.createObject(home.parent, { controller: v.controller })
                else console.warn(c.errorString())
            }
        }
    }
    VersionsDialog { id: versionsDialog }
    HistoryDialog { id: historyDialog }
    MissingSoundsDialog { id: missingSounds }
    MixCheckDialog { id: mixCheck }
    FinishDialog { id: finishDialog }
    Connections { target: ProjectFiles; function onMissingFound() { missingSounds.open() } }
    ProjectInfoDialog { id: projectInfoDialog; onSaved: home.reload() }
    InfoDialog {
        id: gettingStarted
        title: "Make a track in 5 steps"
        body: "1. <b>Tracks</b>: every track is a row in the Sequencer, a lane in the Arrangement and a strip in the Mixer.<br><br>"
            + "2. <b>Sequencer</b>: click the cells to place kicks, claps and hi-hats on the loop section. Right-click a step for a <i>roll</i>. <b>Groove</b> fills the whole kit, by style.<br><br>"
            + "3. <b>Piano roll</b>: select a track and press F7 to draw melodies and bass lines on the same bars, or let <b>Write & edit</b> suggest chords, a bassline or a melody.<br><br>"
            + "4. <b>Arrangement</b>: Ctrl+D duplicates a clip as a linked copy. Drag the lower part of the ruler to set the loop section, then <b>Duplicate section</b> to build the song.<br><br>"
            + "5. <b>Mixer</b>, then <b>File › Export</b>: WAV, MP3 and stems.<br><br>"
            + "<b>Shortcuts</b>: " + [["play", "play/pause"], ["palette", "command palette"], ["search", "search sounds"], ["capture", "capture what you just played"], ["arrangement", "Arrangement"], ["sequencer", "Sequencer"], ["pianoroll", "Piano roll"], ["mixer", "Mixer"], ["save", "save"], ["undo", "undo"]]
                .filter(s => Shortcuts.keys[s[0]]).map(s => Shortcuts.keys[s[0]] + " " + s[1]).join(" · ") + " · change them in Settings › Shortcuts · "
            + "the bottom two letter rows (Z, S, X…) and the top row (Q, W, E…) of your keyboard play notes on the selected instrument."
    }
    InfoDialog {
        id: aboutDialog
        title: "Halfstar Studio " + Studio.version
        body: Studio.channel + " · A free, open-source music workstation by Halfstar Network.<br><br>"
            + "Apache License 2.0 · <a href=\"https://github.com/HalfstarNetwork/Halfstar-Studio\">GitHub</a> · "
            + "<a href=\"https://halfstarnetwork.github.io/Halfstar-Studio/\">Documentation</a>"
    }
}
