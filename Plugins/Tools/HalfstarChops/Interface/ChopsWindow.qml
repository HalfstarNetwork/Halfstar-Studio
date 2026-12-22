// A syllable of a voice, and the melody it will sing
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property var controller
    title: "Vocal chop"
    width: 500
    onClosed: if (controller) controller.stop()
    Connections { target: dlg.controller; function onOpenRequested() { dlg.open() } }

    component Info: Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }

    Info { text: "The syllables that hold a note, in the order they are sung. Click one to hear it." }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: dlg.controller ? dlg.controller.chops : []
            FilterChip { text: modelData; iconName: "play"; implicitHeight: 28; checked: dlg.controller.chosen === index; onClicked: dlg.controller.choose(index) }
        }
    }
    RowLayout {
        spacing: 8
        FormLabel { text: "It sings" }
        HComboBox {
            implicitWidth: 170
            model: dlg.controller ? dlg.controller.styles : []
            currentIndex: dlg.controller ? dlg.controller.style : 0
            onActivated: (i) => dlg.controller.style = i
            tip: "It sings\nA melody in the key of the song, over the chords of the other tracks. Another one each time"
        }
        HCheckBox { text: "Hold long notes"; tip: "Hold long notes\nThe end of the syllable goes back and forth for as long as a note is written"; checked: dlg.controller && dlg.controller.hold; onToggled: dlg.controller.hold = checked }
    }
    Info { text: "On a new sampler track, " + (dlg.controller ? dlg.controller.place.toLowerCase() : "") + ". The original clip does not change." }

    buttons: [
        Item { Layout.fillWidth: true },
        HButton { text: "Cancel"; onClicked: dlg.close() },
        HButton { primary: true; iconName: "mic"; text: "Make it"; onClicked: if (dlg.controller.write()) dlg.close() }
    ]
}
