// Settings › Shortcuts: one line per command. Click its key, then press the new one
import QtQuick
import QtQuick.Layouts
import Halfstar.Core

ColumnLayout {
    id: form
    property string waiting: ""     // command that waits for a key
    property string message: ""
    spacing: 2
    onVisibleChanged: { waiting = ""; message = "" }

    RowLayout {
        Layout.fillWidth: true
        Layout.bottomMargin: 6
        spacing: 12
        Text { text: "Keys of"; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
        HComboBox {
            implicitWidth: 190
            tip: "Keys of\nComing from another studio? The commands that both have take its keys"
            model: Shortcuts.preset < 0 ? Shortcuts.presets.concat(["Yours"]) : Shortcuts.presets
            currentIndex: Shortcuts.preset < 0 ? Shortcuts.presets.length : Shortcuts.preset
            onActivated: (i) => { if (i < Shortcuts.presets.length) { form.message = ""; form.waiting = ""; Shortcuts.usePreset(i) } }
        }
        Item { Layout.fillWidth: true }
    }
    Text {
        Layout.fillWidth: true
        Layout.minimumHeight: 34
        wrapMode: Text.WordWrap
        text: form.waiting ? "Press the new keys. Backspace: no shortcut. Esc: keep the old one."
            : form.message || "Click a key to change it. Letters alone play notes on the selected instrument, so shortcuts need Ctrl, Alt or a function key."
        color: form.waiting || form.message ? Theme.accent : Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 0.5
    }
    Repeater {
        model: Shortcuts.commands
        delegate: ColumnLayout {
            id: line
            required property var modelData
            required property int index
            readonly property bool waiting: form.waiting === modelData.id
            Layout.fillWidth: true
            spacing: 2
            Text {
                visible: line.index === 0 || Shortcuts.commands[line.index - 1].group !== line.modelData.group
                Layout.topMargin: 8
                text: line.modelData.group
                color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5; font.weight: Font.DemiBold
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                spacing: 8
                Text { Layout.fillWidth: true; text: line.modelData.name; elide: Text.ElideRight; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                HButton {
                    visible: !line.modelData.usual
                    flat: true
                    text: "Reset"
                    tip: "Reset\nBack to the usual key"
                    onClicked: { form.waiting = ""; form.message = ""; Shortcuts.reset(line.modelData.id) }
                }
                Rectangle {
                    id: field
                    implicitWidth: 150
                    implicitHeight: 26
                    radius: 7
                    color: area.containsMouse || line.waiting ? Theme.controlHover : Theme.control
                    border.width: line.waiting ? 2 : 0
                    border.color: Theme.accent
                    // Everything is for us while we wait, even what is a shortcut already
                    Keys.onShortcutOverride: (e) => { if (line.waiting) e.accepted = true }
                    Keys.onPressed: (e) => {
                        if (!line.waiting) return
                        e.accepted = true
                        if (e.isAutoRepeat) return
                        const alone = !(e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.ShiftModifier | Qt.MetaModifier))
                        if (alone && e.key === Qt.Key_Escape) { form.waiting = ""; return }
                        if (alone && e.key === Qt.Key_Backspace) { form.waiting = ""; form.message = Shortcuts.assign(line.modelData.id, ""); return }
                        const keys = Shortcuts.describe(e.key, e.modifiers)
                        if (keys === "") return
                        form.waiting = ""
                        form.message = Shortcuts.assign(line.modelData.id, keys)
                    }
                    onActiveFocusChanged: if (!activeFocus && line.waiting) form.waiting = ""
                    Text {
                        anchors.centerIn: parent
                        text: line.waiting ? "…" : line.modelData.key || "none"
                        color: line.modelData.key || line.waiting ? Theme.text : Theme.textDim
                        font.family: Theme.fontFamily
                        font.pointSize: Theme.fontSize - 0.5
                    }
                    MouseArea {
                        id: area
                        anchors.fill: parent
                        hoverEnabled: true
                        Component.onCompleted: Pointers.use(this, "pointer")
                        onClicked: { form.message = ""; field.forceActiveFocus(); form.waiting = line.modelData.id }
                    }
                }
            }
        }
    }
}
