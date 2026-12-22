// The mixes of the song: keep one, change what you like in a copy, and go from one to the other
import QtQuick
import QtQuick.Layouts
import Halfstar.Core

Toolbar {
    id: bar
    readonly property bool several: Mixes.list.length > 0

    ToolLabel { visible: bar.several; text: "Mixes" }
    HFlickable {
        id: view
        visible: bar.several
        Layout.preferredWidth: chips.width
        Layout.maximumWidth: chips.width
        Layout.fillWidth: true
        implicitHeight: 28
        contentWidth: chips.width
        contentHeight: height
        clip: true
        Row {
            id: chips
            spacing: 6
            Repeater {
                model: Mixes.list
                FilterChip {
                    implicitHeight: 28
                    text: modelData.name
                    checked: modelData.id === Mixes.current
                    tip: checked ? modelData.name + "\nThe one you hear and change. Right-click to rename or delete it" : modelData.name + "\nClick to hear this mix. The one you leave stays as it is"
                    onClicked: Mixes.go(modelData.id)
                    MouseArea { anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: menu.popup() }
                    HMenu {
                        id: menu
                        HMenuItem { text: "Rename…"; onTriggered: Mixes.rename(modelData.id) }
                        HMenuItem { text: "Delete"; onTriggered: Mixes.remove(modelData.id) }
                    }
                }
            }
        }
    }
    HButton {
        flat: true
        iconName: "plus"
        text: bar.several ? "" : "Try another mix"
        tip: (bar.several ? "Another mix" : "Try another mix") + "\nKeeps the mix as it is now, and goes on in a copy: volumes, pans, sends and effects. One click goes from one to the other while the song plays. The notes and the clips are the same in all of them"
        onClicked: Mixes.add()
    }
    HButton {
        flat: true
        iconName: "mixer"
        text: "Rough mix"
        tip: "Rough mix\nListens to every track and puts its fader where such a track usually is: the voice and the drums in front, hats and pads behind. A place to start from; undo gives your faders back"
        onClicked: Mixes.rough()
    }
    HButton {
        flat: true
        iconName: "search"
        text: "Check the mix"
        tip: "Check the mix\nListens to the whole song and says in plain words what is wrong: clipping, low notes that are not in the middle, a voice under the music… each with a button to repair it"
        onClicked: if (Mixes.check()) Studio.dialogRequested("mixCheck")
    }
    HButton {
        flat: true
        iconName: "star"
        text: "Finish the song"
        tip: "Finish the song\nWhen the mix is good: listens to the whole song, then sets an EQ and a limiter on the Master, for streaming or for a club. You see what was done, and undo gives your master back"
        onClicked: Studio.dialogRequested("finish")
    }
    Item { Layout.fillWidth: true }
}
