// The studio: Browser on the left, every editor as a closable tab
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Item {
    id: ws
    property var window
    property bool browserVisible: true
    property var openKeys: []           // keys of the open tabs, for the Window menu
    property int current: 0

    // Editors drawn by plugins: { key: { title, icon, tip, file, controller } }
    readonly property var pluginTabs: { const all = {}; for (const v of Plugins.views("tab")) all[v.key] = v; return all }
    readonly property var panelInfo: Object.assign({
        "arrangement": { title: "Arrangement", icon: "song" },
        "sequencer": { title: "Sequencer", icon: "grid" },
        "pianoroll": { title: "Piano roll", icon: "piano" },
        "mixer": { title: "Mixer", icon: "mixer" },
        "control": { title: "Control", icon: "macro" }
    }, pluginTabs)

    ListModel { id: tabs }

    function syncKeys() {
        const k = []
        for (let i = 0; i < tabs.count; ++i) k.push(tabs.get(i).key)
        openKeys = k
    }
    function indexOf(key) {
        for (let i = 0; i < tabs.count; ++i) if (tabs.get(i).key === key) return i
        return -1
    }
    function isOpen(key) { return indexOf(key) >= 0 }
    function showPanel(key) {
        let i = indexOf(key)
        if (i < 0) {
            const info = panelInfo[key]
            if (!info) return
            tabs.append({ key: key, title: info.title, icon: info.icon, trackId: 0 })
            i = tabs.count - 1
            syncKeys()
        }
        current = i
    }
    function openInstrument(trackId, name) {
        const key = "instrument-" + trackId
        let i = indexOf(key)
        if (i < 0) {
            tabs.append({ key: key, title: name, icon: "wave", trackId: trackId })
            i = tabs.count - 1
            syncKeys()
        }
        current = i
    }
    function closeTab(i) {
        if (i < 0 || i >= tabs.count) return
        // stay on the tab that was shown; its neighbour takes over when it is the one that closes
        const next = i < current ? current - 1 : Math.min(current, tabs.count - 2)
        tabs.remove(i)
        current = -1        // the pages below have moved: show the right one again
        current = next
        syncKeys()
    }
    function closeInstrumentTabs() {
        for (let i = tabs.count - 1; i >= 0; --i) if (tabs.get(i).key.startsWith("instrument-")) tabs.remove(i)
        current = Math.min(current, tabs.count - 1)
        syncKeys()
    }
    function nextTab(dir) {
        if (tabs.count > 0) current = (current + dir + tabs.count) % tabs.count
    }
    function searchBrowser() { browserVisible = true; browserPanel.focusSearch() }
    function showBrowserPage(i) { browserVisible = true; browserPanel.page = i }
    function toggleBrowser() { browserVisible = !browserVisible }
    function resetLayout() {
        tabs.clear()
        for (const k of ["arrangement", "sequencer", "pianoroll", "mixer"]) tabs.append({ key: k, title: panelInfo[k].title, icon: panelInfo[k].icon, trackId: 0 })
        current = 1
        browserVisible = true
        syncKeys()
    }
    // The layout (open editor tabs, current tab, Browser) is kept between sessions
    property bool restoring: true
    function saveLayout() {
        if (restoring || Studio.automation) return
        const keys = []
        for (let i = 0; i < tabs.count; ++i) if (!tabs.get(i).key.startsWith("instrument-")) keys.push(tabs.get(i).key)
        Prefs.setValue("layout/tabs", keys.join(","))
        Prefs.setValue("layout/current", tabs.count && current >= 0 && current < tabs.count ? tabs.get(current).key : "")
        Prefs.setValue("layout/browser", browserVisible)
    }
    Component.onCompleted: {
        const saved = String(Prefs.value("layout/tabs", ""))
        const keys = saved.split(",").filter(k => panelInfo[k] !== undefined)
        if (keys.length === 0 || Studio.automation) resetLayout()
        else {
            for (const k of keys) tabs.append({ key: k, title: panelInfo[k].title, icon: panelInfo[k].icon, trackId: 0 })
            current = Math.max(0, indexOf(String(Prefs.value("layout/current", ""))))
            const b = Prefs.value("layout/browser", true)
            browserVisible = b === true || b === "true"
            syncKeys()
        }
        restoring = false
    }
    onCurrentChanged: { saveLayout(); Studio.currentPanel = current >= 0 && current < tabs.count ? tabs.get(current).title : "" }
    onOpenKeysChanged: saveLayout()
    onBrowserVisibleChanged: saveLayout()

    Connections {
        target: Studio
        function onBrowserPageRequested(page) { ws.showBrowserPage(page) }
        function onPanelRequested(name) { ws.showPanel(name) }
        function onInstrumentRequested(trackId, name) { ws.openInstrument(trackId, name) }
        function onTabSwipe(dir) { ws.nextTab(dir) }
    }

    T.SplitView {
        anchors.fill: parent
        orientation: Qt.Horizontal
        handle: Rectangle {
            implicitWidth: 1
            color: Theme.border
            containmentMask: Item { x: -3; width: 7; height: parent ? parent.height : 0 }
        }

        BrowserPanel {
            id: browserPanel
            visible: ws.browserVisible
            T.SplitView.preferredWidth: 260
            T.SplitView.minimumWidth: 180
            onCloseRequested: ws.browserVisible = false
        }

        ColumnLayout {
            T.SplitView.fillWidth: true
            spacing: 0

            // Tab strip
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 38
                color: Theme.window
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                ListView {
                    id: strip
                    anchors.fill: parent
                    anchors.leftMargin: 6
                    orientation: ListView.Horizontal
                    model: tabs
                    spacing: 2
                    interactive: false
                    clip: true
                    cacheBuffer: 10000          // all of them are there: few, and the keyboard goes from one to the next

                    // More tabs than the window is wide: the one in use stays in sight, the others come with the wheel or the arrows
                    readonly property bool tight: contentWidth > width + 1
                    function goTo(x) { contentX = Math.max(originX, Math.min(x, originX + Math.max(0, contentWidth - width))) }
                    function reveal(index) {
                        const tab = itemAtIndex(index), room = 34       // under the arrows
                        if (tab) goTo(tight ? Math.min(Math.max(contentX, tab.x + tab.width + room - width), tab.x - room) : originX)
                    }
                    function revealCurrent() { reveal(ws.current) }
                    onWidthChanged: Qt.callLater(revealCurrent)
                    onContentWidthChanged: Qt.callLater(revealCurrent)
                    Connections { target: ws; function onCurrentChanged() { Qt.callLater(strip.revealCurrent) } }
                    WheelScroll { view: strip }

                    delegate: TabButton {
                        onActiveFocusChanged: if (activeFocus) strip.reveal(index)
                        title: model.title
                        iconName: model.icon
                        active: index === ws.current
                        place: model.key
                        tip: ({ "arrangement": Shortcuts.withKey("Arrangement", Shortcuts.keys.arrangement) + "\nThe song: clips of every track on the timeline",
                                "sequencer": Shortcuts.withKey("Sequencer", Shortcuts.keys.sequencer) + "\nDrums and patterns: one row per track, one cell per step",
                                "pianoroll": Shortcuts.withKey("Piano roll", Shortcuts.keys.pianoroll) + "\nMelodies, chords and basslines of the selected track",
                                "mixer": Shortcuts.withKey("Mixer", Shortcuts.keys.mixer) + "\nVolumes, effects and routing",
                                "control": Shortcuts.withKey("Control", Shortcuts.keys.control) + "\nMacros, LFOs and MIDI controllers: what moves the settings" })[model.key] || (ws.pluginTabs[model.key] ? model.title + "\n" + ws.pluginTabs[model.key].tip : "") || "Instrument\nSounds and controls of this track"
                        onClicked: if (index >= 0) ws.current = index      // -1: just closed
                        onCloseClicked: ws.closeTab(index)
                    }
                }
                component End: ScrollEnd {
                    height: 37
                    color: Theme.window
                    tip: "More tabs\nThe window is too narrow for all of them. The mouse wheel scrolls too"
                    onClicked: strip.goTo(strip.contentX + (last ? 1 : -1) * strip.width * 0.6)
                }
                End { visible: strip.tight && strip.contentX > strip.originX + 1 }
                End { last: true; visible: strip.tight && strip.contentX < strip.originX + strip.contentWidth - strip.width - 1 }
            }

            // Every tab is closed
            Item {
                visible: tabs.count === 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                Column {
                    anchors.centerIn: parent
                    spacing: 14
                    Text { anchors.horizontalCenter: parent.horizontalCenter; text: "Nothing is open"; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 1 }
                    Row {
                        spacing: 8
                        Repeater {
                            model: ["arrangement", "sequencer", "pianoroll", "mixer"]
                            HButton { text: ws.panelInfo[modelData].title; iconName: ws.panelInfo[modelData].icon; onClicked: ws.showPanel(modelData) }
                        }
                    }
                }
            }

            StackLayout {
                visible: tabs.count > 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: ws.current
                Repeater {
                    model: tabs
                    delegate: Loader {
                        // one editor per tab, created when first shown
                        active: true
                        readonly property var plugin: ws.pluginTabs[model.key]
                        Component.onCompleted: if (plugin) setSource(plugin.file, plugin.controller ? { controller: plugin.controller } : {})
                        onStatusChanged: if (status === Loader.Error) console.warn("The tab of a plugin could not be opened: " + plugin.file)
                        sourceComponent: plugin ? null : model.key.startsWith("instrument-") ? instrumentPanel
                                       : model.key === "mixer" ? mixerPanel
                                       : model.key === "control" ? controlPanel
                                       : model.key === "sequencer" ? sequencerPanel
                                       : model.key === "pianoroll" ? pianoRollPanel
                                       : arrangementPanel
                        property int trackId: model.trackId
                    }
                }
            }
        }
    }

    Component { id: arrangementPanel; ArrangementPanel {} }
    Component { id: sequencerPanel; SequencerPanel {} }
    Component { id: pianoRollPanel; PianoRollPanel {} }
    Component { id: mixerPanel; MixerPanel {} }
    Component { id: controlPanel; ControlPanel {} }
    Component {
        id: instrumentPanel
        InstrumentPanel {
            id: ip
            trackId: parent ? parent.trackId : 0
            readonly property string key: "instrument-" + trackId
            onRemoved: Qt.callLater(() => { const i = ws.indexOf(ip.key); if (i >= 0) ws.closeTab(i) })
            onTitleChanged: { const i = ws.indexOf(key); if (i >= 0 && title !== "") tabs.setProperty(i, "title", title) }
        }
    }
}
