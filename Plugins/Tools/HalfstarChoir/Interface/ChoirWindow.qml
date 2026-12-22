// Which voices are added to the one that was recorded
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property var controller
    title: "Backing vocals"
    width: 500
    Connections { target: dlg.controller; function onOpenRequested() { dlg.open() } }

    component Info: Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }

    Info { text: (dlg.controller ? "“" + dlg.controller.sound + "”" : "The voice") + " also sings these, in the key of the song and with its chords. Choose one or several." }
    Repeater {
        model: dlg.controller ? dlg.controller.parts : []
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            HCheckBox { Layout.preferredWidth: 140; text: modelData.name; checked: modelData.chosen; onToggled: dlg.controller.choose(index, checked) }
            Info { text: modelData.hint }
        }
    }
    HCheckBox {
        visible: dlg.controller && dlg.controller.clips > 1
        text: "For all the clips of the track"
        checked: dlg.controller && dlg.controller.whole
        onToggled: dlg.controller.whole = checked
    }
    Info { text: "Each has a track of its own, with the effects of the voice, a little quieter and a few milliseconds late." }

    buttons: [
        Item { Layout.fillWidth: true },
        HButton { text: "Cancel"; onClicked: dlg.close() },
        HButton { primary: true; iconName: "mic"; text: "Add them"; enabled: dlg.controller && dlg.controller.any; onClicked: if (dlg.controller.write()) dlg.close() }
    ]
}
