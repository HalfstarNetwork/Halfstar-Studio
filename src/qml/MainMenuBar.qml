// The application menus, in the title bar
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.MenuBar {
    id: menuBar
    property var workspace
    property bool editing: true         // false: the song is not on the screen, its shortcuts do nothing
    signal homeRequested()
    signal searchRequested()
    signal done()       // the last menu was closed

    // From the button that stands for the menus in a narrow window
    function openFirst() { opening.restart() }
    // (once the bar has its place: the menu that would be under the mouse before that opens instead)
    Timer { id: opening; interval: 40; onTriggered: if (menuBar.visible && menuBar.count > 0) menuBar.itemAt(0).triggered() }
    readonly property bool busy: {
        for (let i = 0; i < count; ++i) if (menuAt(i).visible) return true
        return false
    }
    onBusyChanged: if (!busy) closing.restart()
    // (from one menu to the next, there is none for a moment)
    Timer { id: closing; interval: 120; onTriggered: if (!menuBar.busy) menuBar.done() }

    font.family: Theme.fontFamily
    font.pointSize: Theme.fontSize
    background: Item {}
    delegate: T.MenuBarItem {
        id: mbi
        implicitHeight: 30
        leftPadding: 11
        rightPadding: 11
        font: menuBar.font
        contentItem: Text {
            text: mbi.text.replace("&", "")
            font: mbi.font
            color: Theme.text
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 7
            color: mbi.highlighted || mbi.menu.visible ? Theme.controlHover : mbi.hovered ? Theme.hover : "transparent"
        }
    }

    HMenu {
        title: "&File"
        T.Action { text: "New project…"; shortcut: Shortcuts.keys.newProject; onTriggered: Studio.newProjectRequested() }
        T.Action { text: "Projects…"; shortcut: Shortcuts.keys.projects; onTriggered: menuBar.homeRequested() }
        T.Action { text: "Open file…"; shortcut: Shortcuts.keys.openFile; onTriggered: Studio.openFileDialog() }
        HMenuSeparator {}
        T.Action { text: "Save"; shortcut: Shortcuts.keys.save; enabled: menuBar.editing; onTriggered: Studio.save() }
        T.Action { text: "Save as new project…"; shortcut: Shortcuts.keys.saveAs; enabled: menuBar.editing; onTriggered: Studio.saveAs() }
        T.Action { text: "Save as a template…"; onTriggered: ProjectFiles.saveAsTemplate() }
        T.Action { text: "Project info…"; shortcut: Shortcuts.keys.projectInfo; enabled: menuBar.editing; onTriggered: Studio.editProjectInfo("") }
        T.Action { text: "Versions…"; onTriggered: Studio.showVersions() }
        T.Action { text: "Find missing sounds…"; onTriggered: Studio.dialogRequested("missingSounds") }
        T.Action { text: "Show project folder"; onTriggered: Studio.showProjectFolder("") }
        HMenuSeparator {}
        T.Action { text: "Export (WAV / FLAC / MP3 / stems)…"; shortcut: Shortcuts.keys.export; enabled: menuBar.editing; onTriggered: Studio.showExport() }
        T.Action { text: "Back up the project online…"; onTriggered: Studio.shareRequested("", "") }
        HMenuSeparator {}
        T.Action { text: "Quit"; onTriggered: menuBar.workspace.window.close() }
    }
    HMenu {
        title: "&Edit"
        T.Action { text: "Undo"; shortcut: Shortcuts.keys.undo; enabled: menuBar.editing && Studio.canUndo; onTriggered: Studio.undo() }
        T.Action { text: "Redo"; shortcut: Shortcuts.keys.redo; enabled: menuBar.editing && Studio.canRedo; onTriggered: Studio.redo() }
        T.Action { text: "History…"; shortcut: Shortcuts.keys.history; enabled: menuBar.editing; onTriggered: Studio.dialogRequested("history") }
        HMenuSeparator {}
        T.Action { text: "Rename track…"; shortcut: Shortcuts.keys.renameTrack; enabled: menuBar.editing; onTriggered: Studio.renameTrack() }
        T.Action { text: "Group track"; shortcut: Shortcuts.keys.group; enabled: menuBar.editing; onTriggered: Studio.groupTrack() }
        T.Action { text: "Hear every track (no mute, no solo)"; shortcut: Shortcuts.keys.clearMutes; onTriggered: Studio.clearMutes() }
        T.Action { text: "Capture what I just played"; shortcut: Shortcuts.keys.capture; enabled: menuBar.editing; onTriggered: Studio.capture() }
        HMenuSeparator {}
        T.Action { text: "Settings…"; shortcut: Shortcuts.keys.settings; onTriggered: Studio.showSettings() }
    }
    HMenu {
        id: windowMenu
        title: "&Window"
        T.Action { text: "Browser"; shortcut: Shortcuts.keys.browser; checkable: true; checked: menuBar.workspace ? menuBar.workspace.browserVisible : false; enabled: menuBar.editing; onTriggered: menuBar.workspace.toggleBrowser() }
        T.Action { text: "Search sounds and instruments"; shortcut: Shortcuts.keys.search; enabled: menuBar.editing; onTriggered: menuBar.workspace.searchBrowser() }
        T.Action { text: "Arrangement"; shortcut: Shortcuts.keys.arrangement; checkable: true; checked: menuBar.workspace ? menuBar.workspace.openKeys.indexOf("arrangement") >= 0 : false; enabled: menuBar.editing; onTriggered: menuBar.workspace.showPanel("arrangement") }
        T.Action { text: "Sequencer"; shortcut: Shortcuts.keys.sequencer; checkable: true; checked: menuBar.workspace ? menuBar.workspace.openKeys.indexOf("sequencer") >= 0 : false; enabled: menuBar.editing; onTriggered: menuBar.workspace.showPanel("sequencer") }
        T.Action { text: "Piano roll"; shortcut: Shortcuts.keys.pianoroll; checkable: true; checked: menuBar.workspace ? menuBar.workspace.openKeys.indexOf("pianoroll") >= 0 : false; enabled: menuBar.editing; onTriggered: menuBar.workspace.showPanel("pianoroll") }
        T.Action { text: "Mixer"; shortcut: Shortcuts.keys.mixer; checkable: true; checked: menuBar.workspace ? menuBar.workspace.openKeys.indexOf("mixer") >= 0 : false; enabled: menuBar.editing; onTriggered: menuBar.workspace.showPanel("mixer") }
        T.Action { text: "Control"; shortcut: Shortcuts.keys.control; checkable: true; checked: menuBar.workspace ? menuBar.workspace.openKeys.indexOf("control") >= 0 : false; enabled: menuBar.editing; onTriggered: menuBar.workspace.showPanel("control") }
        // Editors of the plugins
        Instantiator {
            model: Plugins.views("tab")
            delegate: HMenuItem {
                text: modelData.title
                checkable: true
                checked: menuBar.workspace ? menuBar.workspace.openKeys.indexOf(modelData.key) >= 0 : false
                onTriggered: menuBar.workspace.showPanel(modelData.key)
            }
            onObjectAdded: (index, object) => windowMenu.insertItem(7 + index, object)
            onObjectRemoved: (index, object) => windowMenu.removeItem(object)
        }
        HMenu {
            id: instrumentsMenu
            title: "Instruments"
            property var items: []
            onAboutToShow: items = Studio.instrumentTracks()
            Instantiator {
                model: instrumentsMenu.items
                delegate: HMenuItem { text: modelData.name; onTriggered: Studio.openInstrument(modelData.id) }
                onObjectAdded: (index, object) => instrumentsMenu.insertItem(index, object)
                onObjectRemoved: (index, object) => instrumentsMenu.removeItem(object)
            }
        }
        T.Action { text: "Next tab"; shortcut: Shortcuts.keys.nextTab; enabled: menuBar.editing; onTriggered: menuBar.workspace.nextTab(1) }
        T.Action { text: "Previous tab"; shortcut: Shortcuts.keys.previousTab; enabled: menuBar.editing; onTriggered: menuBar.workspace.nextTab(-1) }
        T.Action { text: "Close instrument tabs"; onTriggered: menuBar.workspace.closeInstrumentTabs() }
        HMenuSeparator {}
        T.Action { text: "Command palette…"; shortcut: Shortcuts.keys.palette; enabled: menuBar.editing; onTriggered: menuBar.searchRequested() }
        T.Action { text: "Reset layout"; onTriggered: menuBar.workspace.resetLayout() }
        HMenu {
            title: "Appearance"
            T.Action { text: "Dark"; checkable: true; checked: Studio.appearance === "Dark"; onTriggered: Studio.setAppearance("Dark") }
            T.Action { text: "Light"; checkable: true; checked: Studio.appearance === "Light"; onTriggered: Studio.setAppearance("Light") }
            T.Action { text: "Follow the system"; checkable: true; checked: Studio.appearance === "System"; onTriggered: Studio.setAppearance("System") }
        }
    }
    HMenu {
        title: "&Tools"
        T.Action { text: "Plugins…"; shortcut: Shortcuts.keys.plugins; enabled: menuBar.editing; onTriggered: Studio.showPlugins() }
        T.Action { text: "Community packs and plugins…"; onTriggered: Studio.communityRequested() }
    }
    // Filled by the plugins that have something to put there
    HMenu {
        id: pluginMenu
        title: "&Plugins"
        Instantiator {
            model: Plugins.menu()
            delegate: HMenuItem { text: modelData.text; onTriggered: modelData.action >= 0 ? Plugins.run(modelData.action) : Plugins.optionsRequested(modelData.plugin) }
            onObjectAdded: (i, o) => pluginMenu.insertItem(i, o)
            onObjectRemoved: (i, o) => pluginMenu.removeItem(o)
        }
    }
    HMenu {
        title: "&Help"
        T.Action { text: "Guided tour: your first song"; onTriggered: Guide.start() }
        T.Action { text: "Getting started and shortcuts"; shortcut: Shortcuts.keys.help; onTriggered: Studio.showGettingStarted() }
        T.Action { text: "Documentation"; onTriggered: Studio.openUrl("https://halfstarnetwork.github.io/Halfstar-Studio/") }
        T.Action { text: "Support Halfstar Studio (GitHub Sponsors)…"; onTriggered: Studio.openUrl("https://github.com/sponsors/oscar-soirey") }
        T.Action { text: "About Halfstar Studio"; onTriggered: Studio.showAbout() }
    }
}
