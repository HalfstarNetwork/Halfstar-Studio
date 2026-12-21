// Halfstar Studio — main window (Qt Quick)
import QtQuick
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
    title: (Studio.projectTitle || "Untitled") + (Studio.modified ? " •" : "") + " — Halfstar Studio"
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
        win.visible = true
    }
    // Everything clickable in the title bar takes the clicks; the rest drags the window
    function markInteractive(item) {
        for (let i = 0; i < item.children.length; ++i) {
            const c = item.children[i]
            if (c === titleBar.minimizeButton || c === titleBar.maximizeButton || c === titleBar.closeButton) continue
            if (c instanceof T.AbstractButton || c instanceof T.MenuBar || c.objectName === "interactive") agent.setHitTestVisible(c, true)
            else markInteractive(c)
        }
    }

    onClosing: (close) => { close.accepted = Studio.requestQuit() }

    // Space: play / stop (when no text field has the focus)
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; onActivated: Studio.togglePlay() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TitleBar {
            id: titleBar
            Layout.fillWidth: true
            window: win
            workspace: workspace
            onHomeClicked: home.visible = true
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
                // computer-keyboard piano: keys that no control took
                Keys.onPressed: (e) => { if (!(e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) && Studio.pianoKey(e.key, e.nativeScanCode, true, e.isAutoRepeat)) e.accepted = true }
                Keys.onReleased: (e) => { if (!(e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) && Studio.pianoKey(e.key, e.nativeScanCode, false, e.isAutoRepeat)) e.accepted = true }
            }
            Home {
                id: home
                anchors.fill: parent
                visible: false
                onCloseRequested: { visible = false; workspace.forceActiveFocus() }
            }
        }

        StatusBar { Layout.fillWidth: true }
    }

    Connections {
        target: Studio
        function onHomeRequested() { home.reload(); home.page = 0; home.visible = true }
        function onNewProjectRequested() { home.page = 1; home.visible = true }
        function onProjectOpened() { home.visible = false; workspace.forceActiveFocus() }
        function onPaletteRequested() { palette.open() }
        function onDialogRequested(name) {
            const d = { "export": exportDialog, "settings": settingsDialog }[name]
            if (d) d.open()
        }
    }

    CommandPalette {
        id: palette
        workspace: workspace
        x: (win.width - width) / 2
        y: 90
        onHomeRequested: home.visible = true
    }
    ExportDialog { id: exportDialog }
    SettingsDialog { id: settingsDialog }
}
