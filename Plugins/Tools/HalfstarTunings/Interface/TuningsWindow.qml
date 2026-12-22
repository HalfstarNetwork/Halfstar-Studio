// The tuning of the song, heard with a click on its notes
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property var controller
    title: "Tuning"
    width: 560
    Connections { target: dlg.controller; function onOpenRequested() { dlg.open() } }

    component Info: Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }

    RowLayout {
        spacing: 8
        FormLabel { text: "Tuning" }
        HComboBox {
            Layout.fillWidth: true
            model: dlg.controller ? dlg.controller.names : []
            currentIndex: dlg.controller ? dlg.controller.current : 0
            onActivated: (i) => dlg.controller.choose(i)
            tip: "Tuning\nFor every instrument of the song but the drums"
        }
        HButton { iconName: "folder"; text: "Open…"; tip: "Open a Scala file (.scl)\nThousands of tunings are found in this format"; onClicked: dlg.controller.openFile() }
    }
    Info { text: dlg.controller ? dlg.controller.hint : "" }
    RowLayout {
        spacing: 8
        FormLabel { text: "First note" }
        HComboBox {
            implicitWidth: 90
            enabled: dlg.controller && dlg.controller.current > 0
            model: ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
            currentIndex: dlg.controller ? dlg.controller.root : 0
            onActivated: (i) => dlg.controller.setRoot(i)
            tip: "First note\nThe others are counted from it. It sounds as on a piano, to play with other musicians"
        }
        Item { Layout.fillWidth: true }
        ValueBox { label: "A"; tip: "A\n440 Hz is the usual pitch. Baroque music is often played at 415, some orchestras at 442, and some people like 432"; implicitWidth: 90; from: 400; to: 480; step: 0.5; decimals: 1; suffix: " Hz"; defaultValue: 440; value: dlg.controller ? dlg.controller.a4 : 440; onEdited: (v, done) => dlg.controller.setA4(v, done) }
    }

    // One turn of the scale: how far each key is from that of a piano
    Flow {
        id: keys
        Layout.fillWidth: true
        spacing: 4
        readonly property int count: dlg.controller ? dlg.controller.notes.length : 13
        Repeater {
            model: dlg.controller ? dlg.controller.notes : []
            T.AbstractButton {
                id: note
                enabled: dlg.controller.track !== ""
                width: keys.count > 13 ? 49 : Math.floor((keys.width - 4 * (keys.count - 1)) / keys.count)
                height: 52
                hoverEnabled: true
                Accessible.name: modelData.name + ", " + modelData.cents + " cents"
                background: Rectangle {
                    radius: 6
                    color: note.pressed ? Theme.accent : note.hovered ? Theme.hover : modelData.black ? Theme.field : Theme.control
                    border.width: 1
                    border.color: note.visualFocus ? Theme.accent : Theme.border
                }
                contentItem: Column {
                    topPadding: 6
                    Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: modelData.name; color: note.pressed ? "#ffffff" : Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
                    Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: modelData.cents > 0 ? "+" + modelData.cents : modelData.cents; color: note.pressed ? "#ffffff" : modelData.cents ? Theme.accent : Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
                }
                onPressedChanged: dlg.controller.play(modelData.key, pressed)
            }
        }
    }
    Info { font.pointSize: Theme.fontSize - 1; text: (dlg.controller && dlg.controller.track !== "" ? "Click a note to hear it with “" + dlg.controller.track + "”. " : "Select an instrument to hear them. ") + "In cents, a hundredth of a semitone, from the keys of a piano. VST3 instruments follow when they know how to; VST2 ones stay as they are." }

    buttons: [
        Item { Layout.fillWidth: true },
        HButton { primary: true; text: "Done"; onClicked: dlg.close() }
    ]
}
