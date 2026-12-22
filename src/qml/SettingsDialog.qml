// Settings: General, Audio, Appearance, Editing and Folders
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

T.Popup {
    id: dlg
    property int page: 0
    // Pages: ours, then those of the plugins (a page they draw, or the options of their descriptor)
    readonly property var extra: Prefs.extraPages()
    property var pluginPages: []
    readonly property var entries: [
        { n: "Settings", header: true },
        { n: "General", i: "gear", page: 0 }, { n: "Audio", i: "wave", page: 1 }, { n: "Appearance", i: "star", page: 2 },
        { n: "Editing", i: "pencil", page: 3 }, { n: "Folders", i: "folder", page: 4 }, { n: "Shortcuts", i: "piano", page: 5 },
        { n: "Plugins", header: true }, { n: "All plugins…", i: "grid", page: -1 } ]
        .concat(extra.map((p, i) => ({ n: p.name, i: "plugin", page: 6 + i })))
        .concat(pluginPages.map((p, i) => ({ n: p.title, i: p.icon, page: 6 + extra.length + i, off: !p.enabled })))
    onAboutToShow: pluginPages = Plugins.withOptions()
    onPageChanged: if (page < 0) { page = 0; close(); Studio.showPlugins() }
    function showPlugin(name) {
        pluginPages = Plugins.withOptions()
        const i = pluginPages.findIndex(p => p.name === name)
        if (i >= 0) page = 6 + extra.length + i
        open()
    }
    anchors.centerIn: parent
    width: Math.min(820, parent ? parent.width - 80 : 820)
    height: Math.min(560, parent ? parent.height - 80 : 560)
    modal: true
    focus: true
    padding: 0
    closePolicy: T.Popup.CloseOnEscape
    background: MenuSurface {}

    component Check: HCheckBox {
        property string key
        property bool def: true
        Layout.columnSpan: 2
        checked: Prefs.value(key, def) === true || Prefs.value(key, def) === "true"
        onToggled: Prefs.setValue(key, checked)
    }
    component Hint: Text {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 0.5
    }
    component FieldLabel: Text {
        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
        color: Theme.text
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }

    contentItem: RowLayout {
        MiddleClose { onClosed: dlg.close() }
        spacing: 0
        // Navigation
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 200
            color: Theme.window
            radius: Looks.glass ? 16 : 10
            Rectangle { anchors.right: parent.right; width: parent.radius; height: parent.height; color: Theme.window }
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
            HListView {
                id: nav
                showsScrollBar: false
                anchors.fill: parent
                anchors.margins: 10
                anchors.topMargin: 16
                clip: true
                spacing: 2
                model: dlg.entries
                delegate: Item {
                    required property var modelData
                    readonly property bool current: modelData.page === dlg.page
                    width: nav.width
                    height: modelData.header ? (modelData.n === "Settings" ? 26 : 38) : 32
                    Text {
                        visible: parent.modelData.header === true
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 8
                        x: 10
                        text: parent.modelData.n
                        color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5; font.weight: Font.DemiBold
                    }
                    Rectangle {
                        anchors.fill: parent
                        visible: !parent.modelData.header
                        radius: 7
                        color: parent.current ? Theme.accent : (navArea.containsMouse ? Theme.hover : "transparent")
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            x: 10
                            spacing: 9
                            opacity: modelData.off && !current ? 0.55 : 1
                            Icon { anchors.verticalCenter: parent.verticalCenter; name: modelData.i || "plugin"; size: 15; color: current ? "#ffffff" : Theme.textDim }
                            Text { anchors.verticalCenter: parent.verticalCenter; text: modelData.n; color: current ? "#ffffff" : Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                        }
                        MouseArea { id: navArea; anchors.fill: parent; hoverEnabled: true; onClicked: dlg.page = modelData.page }
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: dlg.page

                // ---- General ----
                SettingsPage {
                    title: "General"
                    subtitle: "Startup, autosave and help."
                    Check { text: "Show the project browser at startup"; key: "ui/showHome" }
                    Check { text: "Reopen the last project at startup"; key: "ui/reopenLast"; def: false }
                    Check { text: "Explain buttons and knobs when the mouse stays on them"; key: "ui/hints" }
                    Check { text: "Show the splash screen while loading"; key: "ui/showSplash" }
                    Check { text: "Show the “Buy me a coffee” message at startup"; key: "ui/showSponsor" }
                    FieldLabel { text: "Autosave every" }
                    HComboBox {
                        readonly property var values: [0, 1, 2, 5, 10, 15, 30]
                        implicitWidth: 150
                        model: ["Off", "1 min", "2 min", "5 min", "10 min", "15 min", "30 min"]
                        currentIndex: Math.max(0, values.indexOf(Number(Prefs.value("project/autosaveMinutes", 2))))
                        onActivated: (i) => Prefs.setValue("project/autosaveMinutes", values[i])
                    }
                    FieldLabel { text: "Versions kept per project" }
                    HComboBox {
                        readonly property var values: [10, 20, 30, 50, 100, 200]
                        implicitWidth: 150
                        model: values.map(v => String(v))
                        currentIndex: Math.max(0, values.indexOf(Number(Prefs.value("project/maxVersions", 30))))
                        onActivated: (i) => Prefs.setValue("project/maxVersions", values[i])
                    }
                    Item { implicitHeight: 6; Layout.columnSpan: 2 }
                    RowLayout {
                        Layout.columnSpan: 2
                        HButton { text: "Start the guided tour"; onClicked: { dlg.close(); Guide.start() } }
                        HButton { primary: true; text: "Support the project on GitHub Sponsors"; onClicked: Studio.openUrl("https://github.com/sponsors/oscar-soirey") }
                    }
                }

                // ---- Audio ----
                SettingsPage {
                    title: "Audio"
                    subtitle: "Where the sound goes and how fast it responds."
                    FieldLabel { text: "Output device" }
                    HComboBox {
                        id: device
                        readonly property var values: Prefs.audioDevices()
                        Layout.fillWidth: true
                        model: values.map(d => d === "" ? "System default" : d)
                        currentIndex: Math.max(0, values.indexOf(String(Prefs.value("audio/device", ""))))
                    }
                    FieldLabel { text: "Buffer size" }
                    HComboBox {
                        id: buffer
                        readonly property var values: [64, 128, 256, 512, 1024, 2048]
                        implicitWidth: 170
                        model: values.map(v => v + " samples")
                        currentIndex: Math.max(0, values.indexOf(Number(Prefs.value("audio/buffer", 256))))
                    }
                    FieldLabel { text: "Sample rate" }
                    HComboBox {
                        id: rate
                        readonly property var values: [44100, 48000, 96000]
                        implicitWidth: 170
                        model: values.map(v => v + " Hz")
                        currentIndex: Math.max(0, values.indexOf(Number(Prefs.value("audio/rate", 48000))))
                    }
                    Item { implicitWidth: 1 }
                    Hint { text: Prefs.audioStatus }
                    Item { implicitWidth: 1 }
                    RowLayout {
                        HButton {
                            primary: true
                            text: "Apply"
                            onClicked: audioError.text = Prefs.applyAudio(device.values[device.currentIndex], buffer.values[buffer.currentIndex], rate.values[rate.currentIndex])
                        }
                        Text { id: audioError; color: "#e5484d"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                    }
                    Item { implicitWidth: 1 }
                    Hint { text: "Lower buffer = less delay when playing live, but more risk of crackles. 256 is a good start." }
                    Check { key: "audio/cores"; text: "Share the tracks between the cores of the processor"; onClicked: Prefs.applyCores() }
                    Item { implicitWidth: 1 }
                    Hint { text: "Big songs play without crackles. Turn it off only if a plugin from elsewhere does not like it." }
                    FieldLabel { text: "Microphone" }
                    HComboBox {
                        readonly property var values: Prefs.inputDevices()
                        Layout.fillWidth: true
                        model: values.map(d => d === "" ? "System default" : d)
                        currentIndex: Math.max(0, values.indexOf(String(Prefs.value("audio/input", ""))))
                        onActivated: (i) => Prefs.setInput(values[i])
                    }
                    FieldLabel { text: "Recording correction" }
                    HComboBox {
                        readonly property var values: [-40, -30, -20, -15, -10, -5, 0, 5, 10, 15, 20, 30, 40, 60, 80, 100]
                        implicitWidth: 170
                        model: values.map(v => v === 0 ? "Automatic" : (v > 0 ? "+" : "−") + Math.abs(v) + " ms")
                        currentIndex: Math.max(0, values.indexOf(Number(Prefs.value("recording/correctionMs", 0))))
                        onActivated: (i) => Prefs.setValue("recording/correctionMs", values[i])
                    }
                    Item { implicitWidth: 1 }
                    Hint { text: "Recordings are moved back by the delay of the sound card. If your takes still sound late, add a few milliseconds; if they sound early, take some off." }
                }

                // ---- Appearance ----
                SettingsPage {
                    title: "Appearance"
                    subtitle: "Light or dark, accent colour, font and size of the interface."
                    FieldLabel { text: "Style"; Layout.alignment: Qt.AlignRight | Qt.AlignTop; topPadding: 8 }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            Repeater {
                                model: Looks.styles
                                delegate: Rectangle {
                                    width: 200; height: 58; radius: 9
                                    color: Looks.current === modelData.name ? Theme.accentSoft : (styleHover.hovered ? Theme.hover : Theme.panelAlt)
                                    border.width: Looks.current === modelData.name ? 2 : 1
                                    border.color: Looks.current === modelData.name ? Theme.accent : Theme.border
                                    opacity: modelData.broken ? 0.6 : 1
                                    HoverHandler { id: styleHover }
                                    Column {
                                        anchors.fill: parent
                                        anchors.margins: 9
                                        spacing: 2
                                        Text { width: parent.width; elide: Text.ElideRight; text: modelData.name + (modelData.builtIn ? "" : "  ·  yours"); color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
                                        Text { width: parent.width; elide: Text.ElideRight; text: modelData.description; color: modelData.broken ? "#e5484d" : Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1.5 }
                                    }
                                    MouseArea { anchors.fill: parent; enabled: !modelData.broken; onClicked: Looks.setStyle(modelData.name) }
                                    Tip { text: modelData.name + "\n" + modelData.description; on: styleHover.hovered }
                                }
                            }
                        }
                        RowLayout {
                            spacing: 6
                            HButton { text: "Import a style…"; onClicked: styleError.text = Looks.importStyle() }
                            HButton { text: "New style…"; onClicked: styleError.text = Looks.createStyle() }
                            HButton { flat: true; iconName: "folder"; text: "Styles folder"; onClicked: Looks.openFolder() }
                            HButton { flat: true; text: "Reload"; tip: "Reads the style files again, after you changed one"; onClicked: Looks.reload() }
                        }
                        Text { id: styleError; visible: text !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#e5484d"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5 }
                        Hint { text: "A style is a small .qml file: knobs and faders (flat or analog) and colours. “New style…” creates one you can edit." }
                        // preview of the controls in the current style
                        RowLayout {
                            spacing: 18
                            Knob { label: "Preview"; implicitWidth: 64; implicitHeight: 66 }
                            HSlider { implicitWidth: 180; value: 0.6 }
                        }
                    }
                    FieldLabel { text: "Appearance" }
                    Rectangle {
                        id: seg
                        implicitWidth: 270; implicitHeight: 30; radius: 8
                        color: Theme.dark ? Qt.darker(Theme.window, 1.1) : Qt.darker(Theme.panel, 1.06)
                        Row {
                            anchors.fill: parent
                            anchors.margins: 2
                            Repeater {
                                model: [ { n: "Dark", m: "Dark" }, { n: "Light", m: "Light" }, { n: "Auto", m: "System" } ]
                                delegate: Rectangle {
                                    width: (seg.width - 4) / 3; height: seg.height - 4; radius: 6
                                    color: Studio.appearance === modelData.m ? (Theme.dark ? Theme.control : "#ffffff") : "transparent"
                                    Text { anchors.centerIn: parent; text: modelData.n; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                                    MouseArea { anchors.fill: parent; onClicked: Studio.setAppearance(modelData.m) }
                                }
                            }
                        }
                    }
                    FieldLabel { text: "Accent colour" }
                    Row {
                        spacing: 9
                        Repeater {
                            model: Prefs.accents()
                            delegate: Rectangle {
                                width: 22; height: 22; radius: 11
                                color: modelData.color
                                border.width: Studio.accent === modelData.name ? 2 : 0
                                border.color: Theme.text
                                MouseArea { anchors.fill: parent; onClicked: Prefs.setAccent(modelData.name) }
                                Tip { text: modelData.name; on: accHover.hovered }
                                HoverHandler { id: accHover }
                            }
                        }
                        Text { anchors.verticalCenter: parent.verticalCenter; leftPadding: 4; text: Studio.accent; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                    }
                    FieldLabel { text: "Font" }
                    HComboBox {
                        id: fontBox
                        readonly property var values: ["Inter", "System"]
                        implicitWidth: 200
                        model: ["Inter (recommended)", "System font"]
                        currentIndex: Math.max(0, values.indexOf(Prefs.fontFamily()))
                        onActivated: (i) => Prefs.setFont(values[i], sizeBox.values[sizeBox.currentIndex])
                    }
                    FieldLabel { text: "Text size" }
                    HComboBox {
                        id: sizeBox
                        readonly property var values: [8.75, 9.5, 10.5, 11.5]
                        implicitWidth: 200
                        model: ["Small", "Default", "Large", "Extra large"]
                        currentIndex: {
                            const cur = Prefs.fontSize()
                            for (let i = 0; i < values.length; ++i) if (Math.abs(values[i] - cur) < 0.1) return i
                            return 1
                        }
                        onActivated: (i) => Prefs.setFont(fontBox.values[fontBox.currentIndex], values[i])
                    }
                    FieldLabel { text: "Interface scale" }
                    RowLayout {
                        HComboBox {
                            id: scaleBox
                            readonly property var values: [0.8, 0.9, 1.0, 1.1, 1.25, 1.5, 1.75, 2.0]
                            implicitWidth: 120
                            model: values.map(v => Math.round(v * 100) + " %")
                            currentIndex: {
                                const cur = Number(Prefs.value("ui/scale", 1.0))
                                for (let i = 0; i < values.length; ++i) if (Math.abs(values[i] - cur) < 0.01) return i
                                return 2
                            }
                            onActivated: (i) => { Prefs.setValue("ui/scale", values[i]); restartBtn.visible = true }
                        }
                        HButton { id: restartBtn; visible: false; text: "Restart now"; onClicked: Prefs.restart() }
                    }
                    Item { implicitWidth: 1 }
                    Hint { text: "Makes every panel, button and text bigger or smaller. Applied after a restart." }
                }

                // ---- Editing ----
                SettingsPage {
                    title: "Editing"
                    subtitle: "How the editors behave while you work."
                    Check { text: "Play sounds when clicking them in the Browser"; key: "browser/preview" }
                    Check { text: "Play notes while drawing in the Piano roll"; key: "pianoroll/audition" }
                    Check { text: "Count in before recording"; key: "recording/countIn"; onClicked: Studio.setClick("countIn", checked ? Math.max(1, Studio.click.countIn) : 0) }
                    Check { text: "Show the editor of VST instruments in the Instrument window"; key: "plugins/editorInside"; onClicked: Prefs.pluginsInside = checked }
                    Hint { Layout.columnSpan: 2; text: "Turned off, a button opens it in a window of its own." }
                    FieldLabel { text: "Piano roll grid" }
                    HComboBox {
                        implicitWidth: 170
                        model: ["1/4 (beat)", "1/8", "1/16 (step)", "1/32", "1/8 triplet", "1/16 triplet", "1/32 triplet", "Off"]
                        currentIndex: Number(Prefs.value("pianoroll/snap", 2))
                        onActivated: (i) => Prefs.setValue("pianoroll/snap", i)
                    }
                }

                // ---- Folders ----
                SettingsPage {
                    title: "Folders"
                    subtitle: "Where Halfstar Studio keeps your work."
                    Repeater {
                        model: [ { n: "Projects", k: "folders/projects" }, { n: "Exports", k: "export/folder" }, { n: "Recordings", k: "folders/recordings" } ]
                        delegate: Item {
                            Layout.columnSpan: 2
                            Layout.fillWidth: true
                            implicitHeight: 30
                            property string path: Prefs.folder(modelData.k)
                            RowLayout {
                                anchors.fill: parent
                                spacing: 8
                                FieldLabel { text: modelData.n; Layout.preferredWidth: 80 }
                                HTextField { Layout.fillWidth: true; readOnly: true; text: parent.parent.path }
                                HButton { text: "Change…"; onClicked: { const d = Prefs.pickFolder(modelData.k); if (d) parent.parent.path = d } }
                                HButton { text: "Open"; onClicked: Prefs.openFolder(parent.parent.path) }
                            }
                        }
                    }
                }

                // ---- Shortcuts ----
                SettingsPage {
                    title: "Shortcuts"
                    subtitle: "The keys of the commands."
                    ShortcutsForm { Layout.columnSpan: 2; Layout.fillWidth: true }
                }

                // ---- Pages added by plugins ----
                Repeater {
                    model: Prefs.extraPages()
                    delegate: SettingsPage {
                        id: extraPage
                        readonly property int pageIndex: index
                        property var fields: Prefs.extraFields(index)
                        title: modelData.name
                        subtitle: modelData.subtitle
                        Repeater {
                            model: extraPage.fields
                            delegate: RowLayout {
                                Layout.columnSpan: 2
                                Layout.fillWidth: true
                                spacing: 14
                                FieldLabel { visible: modelData.kind === "choice"; text: modelData.label; Layout.preferredWidth: 150; horizontalAlignment: Text.AlignRight }
                                HComboBox {
                                    visible: modelData.kind === "choice"
                                    implicitWidth: 260
                                    model: modelData.options || []
                                    currentIndex: modelData.options ? Math.max(0, modelData.options.indexOf(modelData.value)) : -1
                                    onActivated: (i) => Prefs.setExtra(extraPage.pageIndex, modelData.id, modelData.options[i])
                                }
                                HCheckBox {
                                    visible: modelData.kind === "check"
                                    text: modelData.label
                                    checked: modelData.value === true
                                    onToggled: Prefs.setExtra(extraPage.pageIndex, modelData.id, checked)
                                }
                                Hint { visible: modelData.kind === "hint"; text: modelData.label }
                            }
                        }
                    }
                }

                // ---- Options of the plugins ----
                Repeater {
                    model: dlg.pluginPages
                    delegate: SettingsPage {
                        title: modelData.title
                        subtitle: modelData.description
                        HCheckBox {
                            Layout.columnSpan: 2
                            text: "Use this plugin"
                            tip: "Takes effect at the next start of Halfstar Studio"
                            checked: modelData.wanted
                            onToggled: { Plugins.setEnabled(modelData.name, checked); restartRow.visible = Plugins.restartRequired }
                        }
                        RowLayout {
                            id: restartRow
                            visible: modelData.wanted !== modelData.enabled
                            Layout.columnSpan: 2
                            Hint { text: "Applied after a restart." }
                            HButton { text: "Restart now"; onClicked: Plugins.restart() }
                        }
                        Item { implicitHeight: 2; Layout.columnSpan: 2 }
                        PluginOptionsForm { visible: modelData.enabled; Layout.columnSpan: 2; Layout.fillWidth: true; plugin: modelData.name }
                        Hint { visible: !modelData.enabled; Layout.columnSpan: 2; text: "This plugin is off. Turn it on to see its options." }
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 12
                Item { Layout.fillWidth: true }
                HButton { primary: true; text: "Done"; onClicked: dlg.close() }
            }
        }
    }
}
