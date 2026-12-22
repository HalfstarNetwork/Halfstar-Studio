// Export: WAV, FLAC, MP3 and stems of the whole song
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
        part.model = exp.parts()
        part.currentIndex = 0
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
        FormLabel { text: "Artist" }
        HTextField {
            Layout.fillWidth: true
            text: exp.artist
            onEditingFinished: exp.artist = text
            placeholderText: "Your name, for players"
            tip: "Artist\nPlayers show it with the title of the project. The tempo, the key and the lyrics are written in the files too"
        }

        FormLabel { text: "Part" }
        HComboBox {
            id: part
            Layout.fillWidth: true
            model: exp.parts()
            tip: "Part\nThe whole song, or only the bars of the loop section: to send an idea, or to make a loop for another project"
        }
        FormLabel { text: "Formats" }
        RowLayout {
            HCheckBox { id: wav; text: "WAV (studio quality)"; tip: "WAV\nThe full quality, for distribution and mastering"; checked: true }
            HComboBox { id: bits; enabled: wav.checked; implicitWidth: 140; model: ["24-bit", "16-bit", "32-bit float"] }
        }
        Item { visible: exp.flacAvailable; implicitWidth: 1 }
        RowLayout {
            visible: exp.flacAvailable
            HCheckBox { id: flac; text: "FLAC (studio quality, lighter)"; tip: "FLAC\nExactly the quality of WAV in about half the size. To keep, to send, and for the stores that take it" }
            HComboBox { id: flacBits; enabled: flac.checked; implicitWidth: 140; model: ["24-bit", "16-bit"] }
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
        FormLabel { text: "Level" }
        HComboBox {
            id: level
            readonly property var values: [0, -14, -9, 1]
            Layout.fillWidth: true
            enabled: wav.checked || flac.checked || mp3.checked
            model: ["As mixed", "Streaming · −14 LUFS (Spotify, YouTube…)", "Loud · −9 LUFS (clubs, beats)", "As loud as its peaks allow (−1 dB)"]
            tip: "Level\nThe file is raised or lowered as a whole, never compressed, and its peaks stay under −1 dB. Stems keep the level of the mix"
        }
    }
    Text {
        id: scope
        visible: !dlg.done
        text: dlg.visible ? exp.scopeText(part.currentIndex) : ""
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
        text: dlg.done ? "Your files are in " + exp.folder + "." + (exp.report !== "" ? "\n\n" + exp.report : "") : dlg.error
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
                                    flac.checked, [24, 16][flacBits.currentIndex], mp3.checked, [320, 256, 192][kbps.currentIndex], stems.checked,
                                    part.currentIndex, level.values[level.currentIndex])
                dlg.done = dlg.error === ""
            }
        },
        HButton { visible: dlg.done; primary: true; text: "Open the folder"; onClicked: { exp.openFolder(); dlg.close() } }
    ]
}
