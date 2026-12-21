// Export: WAV, MP3 and stems of the whole song
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    title: done ? "Export finished" : "Export"
    property bool done: false
    property string error: ""

    ExportController { id: exp }

    onAboutToShow: {
        done = false
        error = ""
        nameField.text = exp.projectTitle()
        scope.text = exp.scopeText()
        mp3.checked = exp.mp3Available
    }

    // ---- Settings ----
    GridLayout {
        visible: !dlg.done
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 12
        rowSpacing: 10
        enabled: !exp.busy

        FormLabel { text: "Folder" }
        RowLayout {
            Layout.fillWidth: true
            HTextField { Layout.fillWidth: true; text: exp.folder; onEditingFinished: exp.folder = text }
            HButton { text: "Choose…"; onClicked: exp.browse() }
        }
        FormLabel { text: "Name" }
        HTextField { id: nameField; Layout.fillWidth: true }

        FormLabel { text: "Formats" }
        RowLayout {
            HCheckBox { id: wav; text: "WAV (studio quality)"; tip: "WAV\nThe full quality, for distribution and mastering"; checked: true }
            HComboBox { id: bits; enabled: wav.checked; implicitWidth: 140; model: ["24-bit", "16-bit", "32-bit float"] }
        }
        Item { implicitWidth: 1 }
        RowLayout {
            HCheckBox {
                id: mp3
                text: "MP3 (to share)"
                enabled: exp.mp3Available
                tip: exp.mp3Available ? "MP3\nSmaller files, to send or post" : "Turn on the “MP3 Export” plugin in Tools › Plugins to export MP3 files."
            }
            HComboBox { id: kbps; enabled: mp3.checked; implicitWidth: 140; model: ["320 kbps", "256 kbps", "192 kbps"]; currentIndex: exp.defaultMp3() }
        }
        Item { implicitWidth: 1 }
        HCheckBox { id: stems; text: "Stems — one WAV file per track"; tip: "Stems\nTo mix elsewhere, or to send to someone who will" }
    }
    Text {
        id: scope
        visible: !dlg.done
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 0.5
    }
    HSlider {
        visible: exp.busy
        Layout.fillWidth: true
        enabled: false
        from: 0; to: 1
        value: exp.progress
        handle: Item {}
    }
    Text {
        visible: dlg.error !== "" || dlg.done
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: dlg.done ? "Your files are in " + exp.folder + "." : dlg.error
        color: dlg.done ? Theme.text : "#e5484d"
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }

    RowLayout {
        visible: dlg.done && Share.targets.some(t => t.music) && exp.lastFile !== ""
        spacing: 8
        Text { text: "Send it to"; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
        Repeater {
            model: Share.targets.filter(t => t.music)
            HButton { iconName: modelData.icon; text: modelData.name; onClicked: { dlg.close(); shareDialog.current = index; Studio.shareRequested(exp.lastFile, nameField.text) } }
        }
    }

    buttons: [
        Item { Layout.fillWidth: true },
        HButton {
            text: dlg.done ? "Close" : (exp.busy ? "Stop" : "Cancel")
            onClicked: exp.busy ? exp.cancel() : dlg.close()
        },
        HButton {
            visible: !dlg.done
            primary: true
            enabled: !exp.busy
            text: exp.busy ? "Exporting… " + Math.round(exp.progress * 100) + " %" : "Export"
            onClicked: {
                dlg.error = exp.run(nameField.text, wav.checked, [24, 16, 32][bits.currentIndex],
                                    mp3.checked, [320, 256, 192][kbps.currentIndex], stems.checked)
                dlg.done = dlg.error === ""
            }
        },
        HButton { visible: dlg.done; primary: true; text: "Open the folder"; onClicked: { exp.openFolder(); dlg.close() } }
    ]
}
