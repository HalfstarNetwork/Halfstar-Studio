// A variation of the loop section, heard while it is chosen
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property var controller
    title: "Variation"
    width: 500
    onClosed: if (controller) controller.cancel()       // nothing to take back after "Keep"
    Connections {
        target: dlg.controller
        function onOpenRequested() { dlg.open() }
        function onCloseRequested() { dlg.close() }
    }

    component Info: Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }

    Info { text: (dlg.controller ? dlg.controller.place : "") + ": a few notes change, the strong ones stay. The rest of the song is left as it is. Press play and listen." }
    RowLayout {
        spacing: 8
        FormLabel { text: "Different" }
        Info { Layout.fillWidth: false; text: "A little" }
        HSlider { Layout.fillWidth: true; from: 0.05; to: 1; value: dlg.controller ? dlg.controller.amount : 0.4; onMoved: dlg.controller.amount = value }
        Info { Layout.fillWidth: false; text: "A lot" }
    }
    RowLayout {
        spacing: 8
        FormLabel { text: "Version" }
        HIconButton { iconName: "left"; enabled: dlg.controller && dlg.controller.number > 1; tip: "The one before"; onClicked: dlg.controller.another(-1) }
        Text { Layout.preferredWidth: 24; horizontalAlignment: Text.AlignHCenter; text: dlg.controller ? dlg.controller.number : ""; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
        HButton { iconName: "dice"; text: "Another one"; tip: "Another one\nOther notes change. The arrow brings the one before back"; onClicked: dlg.controller.another(1) }
    }
    Info { text: "Tracks" }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: dlg.controller ? dlg.controller.tracks : []
            FilterChip { text: modelData.name; tint: modelData.color; checked: modelData.on; count: modelData.on ? modelData.changes : -1; tip: modelData.name + "\n" + (modelData.on ? modelData.changes + " notes are not as they were" : "Stays as it is"); onClicked: dlg.controller.toggleTrack(modelData.id) }
        }
    }

    buttons: [
        HButton { iconName: Studio.playing ? "stop" : "play"; text: Studio.playing ? "Stop" : "Play"; onClicked: Studio.togglePlay() },
        Item { Layout.fillWidth: true },
        HButton { text: "Cancel"; onClicked: dlg.close() },
        HButton { primary: true; text: "Keep"; onClicked: dlg.controller.accept() }
    ]
}
