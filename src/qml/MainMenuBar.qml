// The application menus, in the title bar
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.MenuBar {
    id: menuBar
    property var workspace
    signal homeRequested()
    signal searchRequested()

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
        T.Action { text: "New project…"; shortcut: "Ctrl+N"; onTriggered: Studio.newProjectRequested() }
        T.Action { text: "Projects…"; shortcut: "Ctrl+Shift+O"; onTriggered: menuBar.homeRequested() }
        T.Action { text: "Open file…"; shortcut: "Ctrl+O"; onTriggered: Studio.openFileDialog() }
        HMenuSeparator {}
        T.Action { text: "Save"; shortcut: "Ctrl+S"; onTriggered: Studio.save() }
        T.Action { text: "Save as new project…"; shortcut: "Ctrl+Shift+S"; onTriggered: Studio.saveAs() }
        T.Action { text: "Save as a template…"; onTriggered: ProjectFiles.saveAsTemplate() }
        T.Action { text: "Project info…"; shortcut: "Ctrl+I"; onTriggered: Studio.editProjectInfo("") }
        T.Action { text: "Versions…"; onTriggered: Studio.showVersions() }
        T.Action { text: "Find missing sounds…"; onTriggered: Studio.dialogRequested("missingSounds") }
        T.Action { text: "Show project folder"; onTriggered: Studio.showProjectFolder("") }
        HMenuSeparator {}
        T.Action { text: "Export (WAV / MP3 / stems)…"; shortcut: "Ctrl+E"; onTriggered: Studio.showExport() }
        T.Action { text: "Back up the project online…"; onTriggered: Studio.shareRequested("", "") }
        HMenuSeparator {}
        T.Action { text: "Quit"; onTriggered: menuBar.workspace.window.close() }
    }
    HMenu {
        title: "&Edit"
        T.Action { text: "Undo"; shortcut: "Ctrl+Z"; enabled: Studio.canUndo; onTriggered: Studio.undo() }
        T.Action { text: "Redo"; shortcut: "Ctrl+Y"; enabled: Studio.canRedo; onTriggered: Studio.redo() }
        HMenuSeparator {}
        T.Action { text: "Rename track…"; shortcut: "F2"; onTriggered: Studio.renameTrack() }
        T.Action { text: "Capture what I just played"; shortcut: "Ctrl+Shift+C"; onTriggered: Studio.capture() }
        HMenuSeparator {}
        T.Action { text: "Settings…"; shortcut: "Ctrl+,"; onTriggered: Studio.showSettings() }
    }
    HMenu {
        id: windowMenu
        title: "&Window"
        T.Action { text: "Browser"; shortcut: "F8"; checkable: true; checked: menuBar.workspace ? menuBar.workspace.browserVisible : false; onTriggered: menuBar.workspace.toggleBrowser() }
        T.Action { text: "Search sounds and instruments"; shortcut: "Ctrl+F"; onTriggered: menuBar.workspace.searchBrowser() }
        T.Action { text: "Arrangement"; shortcut: "F5"; checkable: true; checked: menuBar.workspace ? menuBar.workspace.openKeys.indexOf("arrangement") >= 0 : false; onTriggered: menuBar.workspace.showPanel("arrangement") }
        T.Action { text: "Sequencer"; shortcut: "F6"; checkable: true; checked: menuBar.workspace ? menuBar.workspace.openKeys.indexOf("sequencer") >= 0 : false; onTriggered: menuBar.workspace.showPanel("sequencer") }
        T.Action { text: "Piano roll"; shortcut: "F7"; checkable: true; checked: menuBar.workspace ? menuBar.workspace.openKeys.indexOf("pianoroll") >= 0 : false; onTriggered: menuBar.workspace.showPanel("pianoroll") }
        T.Action { text: "Mixer"; shortcut: "F9"; checkable: true; checked: menuBar.workspace ? menuBar.workspace.openKeys.indexOf("mixer") >= 0 : false; onTriggered: menuBar.workspace.showPanel("mixer") }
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
        T.Action { text: "Next tab"; shortcut: "Ctrl+Tab"; onTriggered: menuBar.workspace.nextTab(1) }
        T.Action { text: "Previous tab"; shortcut: "Ctrl+Shift+Tab"; onTriggered: menuBar.workspace.nextTab(-1) }
        T.Action { text: "Close instrument tabs"; onTriggered: menuBar.workspace.closeInstrumentTabs() }
        HMenuSeparator {}
        T.Action { text: "Command palette…"; shortcut: "Ctrl+K"; onTriggered: menuBar.searchRequested() }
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
        T.Action { text: "Plugins…"; shortcut: "Ctrl+Shift+P"; onTriggered: Studio.showPlugins() }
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
        T.Action { text: "Getting started and shortcuts"; shortcut: "F1"; onTriggered: Studio.showGettingStarted() }
        T.Action { text: "Documentation"; onTriggered: Studio.openUrl("https://halfstarnetwork.github.io/Halfstar-Studio/") }
        T.Action { text: "Support Halfstar Studio (GitHub Sponsors)…"; onTriggered: Studio.openUrl("https://github.com/sponsors/oscar-soirey") }
        T.Action { text: "About Halfstar Studio"; onTriggered: Studio.showAbout() }
    }
}
