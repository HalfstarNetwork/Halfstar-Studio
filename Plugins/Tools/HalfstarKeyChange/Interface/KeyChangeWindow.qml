// The key of the song, or of the bars of the loop section
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property var controller
    readonly property int by: controller ? controller.by : 0
    title: "Change the key"
    width: 520
    Connections { target: dlg.controller; function onOpenRequested() { dlg.open() } }

    component Info: Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }

    Row {
        spacing: 6
        FilterChip { text: "The whole song"; implicitHeight: 28; checked: dlg.controller && !dlg.controller.section; onClicked: dlg.controller.section = false }
        FilterChip { text: dlg.controller ? dlg.controller.place : ""; tip: "The loop section only\nFor a last chorus a tone higher. The key of the song stays, and copies of these clips do not move"; implicitHeight: 28; checked: dlg.controller && dlg.controller.section; onClicked: dlg.controller.section = true }
    }
    RowLayout {
        spacing: 8
        FormLabel { text: "Semitones" }
        HIconButton { iconName: "minus"; enabled: dlg.by > -12; tip: "Lower"; onClicked: dlg.controller.by = dlg.by - 1 }
        Text { Layout.preferredWidth: 34; horizontalAlignment: Text.AlignHCenter; text: dlg.by > 0 ? "+" + dlg.by : dlg.by; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 2; font.weight: Font.DemiBold }
        HIconButton { iconName: "plus"; enabled: dlg.by < 12; tip: "Higher"; onClicked: dlg.controller.by = dlg.by + 1 }
        Item { Layout.fillWidth: true }
        Text {
            visible: dlg.controller && dlg.controller.from !== ""
            text: dlg.controller ? dlg.controller.from + "  →  " + dlg.controller.to : ""
            color: Theme.text
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize + 1
            font.weight: Font.DemiBold
        }
    }
    RowLayout {
        visible: dlg.controller && !dlg.controller.section && dlg.controller.scales.length > 1
        spacing: 8
        FormLabel { text: "Scale" }
        HComboBox {
            implicitWidth: 180
            model: dlg.controller ? dlg.controller.scales : []
            currentIndex: dlg.controller ? dlg.controller.scale : 0
            onActivated: (i) => dlg.controller.scale = i
            tip: "Scale\nFrom minor to major, for instance: each note keeps its place in the scale. Recordings are not changed that way"
        }
    }
    Info { text: "Tracks that move" }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: dlg.controller ? dlg.controller.tracks : []
            FilterChip { text: modelData.name; tint: modelData.color; checked: modelData.on; onClicked: dlg.controller.toggleTrack(modelData.id) }
        }
    }
    Info {
        visible: dlg.controller && dlg.controller.recordings
        text: Math.abs(dlg.by) > 4 ? "That is far for recordings: a voice will sound unnatural. Sing it again in the new key if you can." : "Recordings are moved without changing their length."
        color: Math.abs(dlg.by) > 4 ? "#e08a2c" : Theme.textDim
    }

    buttons: [
        Item { Layout.fillWidth: true },
        HButton { text: "Cancel"; onClicked: dlg.close() },
        HButton { primary: true; text: "Change"; enabled: dlg.by !== 0 || (dlg.controller && !dlg.controller.section && dlg.controller.scale > 0); onClicked: { dlg.close(); dlg.controller.apply() } }
    ]
}
