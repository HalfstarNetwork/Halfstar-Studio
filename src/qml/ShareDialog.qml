// Sends an export, or the whole project, to an online account
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property string file: ""              // empty: the project
    property string songTitle: ""
    property int current: 0
    readonly property bool project: file === ""
    readonly property var list: Share.targets.filter(t => project ? t.projects : t.music)
    readonly property var target: list[current] || null
    title: project ? "Back up the project online" : "Share"
    width: 520

    function shareFile(path, name) { file = path; songTitle = name; start() }
    function shareProject() { file = ""; start() }
    function start() { current = Math.min(current, Math.max(0, list.length - 1)); Share.reset(); nameField.text = songTitle; notes.text = ""; genre.text = ""; if (target) secret.checked = target.isPrivate; open() }

    component Info: Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }

    Info { visible: dlg.list.length === 0; text: "No sharing plugin is on. Turn on SoundCloud or Google Drive in Tools › Plugins, then restart Halfstar Studio." }
    Row {
        spacing: 6
        Repeater {
            model: dlg.list
            FilterChip { text: modelData.name; iconName: modelData.icon; tint: modelData.color; checked: dlg.current === index; implicitHeight: 30; enabled: !Share.busy; onClicked: { dlg.current = index; Share.reset() } }
        }
    }
    // Account
    RowLayout {
        visible: dlg.target !== null
        Layout.fillWidth: true
        spacing: 10
        Info {
            text: !dlg.target ? "" : dlg.target.hint !== "" ? dlg.target.hint : dlg.target.connected ? "Connected" + (dlg.target.account !== "" ? " as " + dlg.target.account : "") + "."
                : Share.connecting ? "Finish signing in in your web browser…" : "Your account is not connected yet. You will sign in in your web browser."
        }
        HButton { visible: dlg.target && dlg.target.hint !== ""; text: "Options…"; onClicked: Plugins.optionsRequested(dlg.target.plugin) }
        HButton { visible: dlg.target && dlg.target.hint === "" && !dlg.target.connected && !Share.connecting; primary: true; text: "Sign in with " + (dlg.target ? dlg.target.name : ""); onClicked: Share.connectAccount(dlg.target.id) }
        HButton { visible: dlg.target && Share.connecting; text: "Cancel"; onClicked: Share.cancelConnect(dlg.target.id) }
        HButton { visible: dlg.target && dlg.target.connected; flat: true; enabled: !Share.busy; text: "Disconnect"; onClicked: Share.disconnectAccount(dlg.target.id) }
    }
    GridLayout {
        visible: dlg.target && dlg.target.connected && !dlg.project && !Share.sent
        enabled: !Share.busy
        Layout.fillWidth: true
        columns: 2; columnSpacing: 12; rowSpacing: 10
        FormLabel { text: "Title" }
        HTextField { id: nameField; Layout.fillWidth: true }
        FormLabel { text: "Description" }
        HTextField { id: notes; Layout.fillWidth: true }
        FormLabel { visible: dlg.target && dlg.target.privacy; text: "Genre" }
        HTextField { id: genre; visible: dlg.target && dlg.target.privacy; Layout.fillWidth: true }
        Item { visible: secret.visible; implicitWidth: 1 }
        HCheckBox { id: secret; visible: dlg.target && dlg.target.privacy; text: "Private: only people with the link can listen"; checked: true }
    }
    Info { visible: dlg.project && dlg.target && dlg.target.connected && !Share.sent; text: "The project folder is sent as a ZIP file, with its sounds and recordings." }
    HSlider { visible: Share.busy; Layout.fillWidth: true; enabled: false; from: 0; to: 1; value: Share.progress; handle: Item {} }
    Text { visible: Share.error !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: Share.error; color: "#e5484d"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
    Text { visible: Share.sent; Layout.fillWidth: true; text: "Sent."; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }

    buttons: [
        HButton { visible: dlg.list.length === 0; text: "Open the plugins…"; onClicked: { dlg.close(); Studio.showPlugins() } },
        Item { Layout.fillWidth: true },
        HButton { text: Share.busy ? "Stop" : "Close"; onClicked: Share.busy ? Share.cancel() : dlg.close() },
        HButton { visible: Share.sent && Share.link !== ""; primary: true; text: "Open the page"; onClicked: Studio.openUrl(Share.link) },
        HButton {
            visible: !Share.sent
            primary: true
            enabled: dlg.target !== null && dlg.target.connected && !Share.busy && (dlg.project || nameField.text !== "")
            text: Share.busy ? "Sending… " + Math.round(Share.progress * 100) + " %" : "Send"
            onClicked: dlg.project ? Share.sendProject(dlg.target.id) : Share.sendFile(dlg.target.id, dlg.file, nameField.text, notes.text, genre.text, secret.checked)
        }
    ]
}
