// An editor in one file: copy the PadGrid folder to Music/Halfstar Studio/Plugins, turn it on in
// Tools › Plugins and restart. It is then in the Window menu.
// "Notes" gives the notes of the selected track, "Theme" the colours, "Studio" the transport.
import QtQuick
import Halfstar.Core

Rectangle {
    color: Theme.panel
    readonly property int step: 24      // ticks: a sixteenth note

    Text {
        x: 20; y: 16
        text: Notes.track ? Notes.trackName + " · " + Notes.notes.length + " notes" : "Select an instrument"
        color: Theme.text
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize + 2
    }
    Grid {
        anchors.centerIn: parent
        columns: 8
        spacing: 8
        Repeater {
            model: 32
            Rectangle {
                id: pad
                readonly property int key: 48 + (3 - Math.floor(index / 8)) * 8 + index % 8
                readonly property bool sounding: Notes.position >= 0 && Notes.notes.some(n => n.key === key && n.start <= Notes.position && n.start + n.length > Notes.position)
                width: 64; height: 64; radius: 8
                color: sounding || press.pressed ? Theme.accent : Theme.control
                MouseArea {
                    id: press
                    anchors.fill: parent
                    enabled: Notes.track > 0
                    onPressed: Notes.play(pad.key, true)
                    onReleased: Notes.play(pad.key, false)
                    onClicked: {
                        const at = Math.max(0, Notes.position)
                        Notes.add(Math.floor(at / step) * step, step, pad.key)
                        Notes.commit("Pad grid")
                    }
                }
            }
        }
    }
}
