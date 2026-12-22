// The note effects of an instrument, in the order the notes go through them, and the settings of the open one
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

ColumnLayout {
    id: bar
    property alias trackId: fx.trackId
    property real room: 600             // height of the tab
    spacing: 0
    readonly property var open: fx.effects.find(e => e.uid === fx.current) || null

    NoteEffects { id: fx }

    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 12
        Layout.rightMargin: 12
        Layout.topMargin: 6
        Layout.bottomMargin: 6
        spacing: 6
        ToolLabel { text: fx.notesFrom !== "" ? "Notes of" : "Notes" }
        HButton {
            visible: fx.notesFrom !== ""
            text: fx.notesFrom
            tip: "This track is a layer\nIt plays the notes of " + fx.notesFrom + ", besides its own. Click to change that"
            onClicked: fx.showLayers()
        }
        Repeater {
            model: fx.effects
            RowLayout {
                spacing: 6
                Icon { name: "right"; size: 10; color: Theme.textDim }
                Rectangle {
                    id: chip
                    implicitWidth: row.implicitWidth + 14
                    implicitHeight: 28
                    radius: Looks.glass ? 14 : 7
                    color: fx.current === modelData.uid ? Theme.selection : area.containsMouse ? Theme.controlHover : Theme.control
                    border.width: fx.current === modelData.uid ? 1 : 0
                    border.color: Theme.accent
                    MouseArea {
                        id: area
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: (m) => {
                            if (m.button === Qt.RightButton) chipMenu.popup()
                            else fx.current = fx.current === modelData.uid ? 0 : modelData.uid
                        }
                    }
                    Tip { text: modelData.known ? modelData.name + "\nClick to see its settings, right-click for more" : modelData.name + "\nIts plugin is off (Tools › Plugins): the notes go through as they are"; on: area.containsMouse }
                    Row {
                        id: row
                        anchors.centerIn: parent
                        spacing: 6
                        HCheckBox { anchors.verticalCenter: parent.verticalCenter; checked: modelData.enabled; tip: "On / off\nOff: the notes go through as they are"; onToggled: fx.setEnabled(modelData.uid, checked) }
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 18; height: 18; radius: 4
                            color: modelData.color
                            opacity: modelData.enabled && modelData.known ? 1 : 0.4
                            Icon { anchors.centerIn: parent; name: modelData.icon; size: 12; color: "#ffffff" }
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.name
                            font.family: Theme.fontFamily; font.pointSize: Theme.fontSize
                            color: modelData.enabled && modelData.known ? Theme.text : Theme.textDim
                        }
                    }
                    HMenu {
                        id: chipMenu
                        HMenuItem { text: "Earlier"; enabled: index > 0; onTriggered: fx.move(modelData.uid, index - 1) }
                        HMenuItem { text: "Later"; enabled: index + 1 < fx.effects.length; onTriggered: fx.move(modelData.uid, index + 2) }
                        HMenuSeparator {}
                        HMenuItem { text: "Remove"; onTriggered: fx.remove(modelData.uid) }
                    }
                }
            }
        }
        HButton {
            visible: fx.types.length > 0
            enabled: !fx.full
            flat: true
            iconName: "plus"
            text: fx.effects.length ? "" : "Note effect"
            tip: types.visible ? "" : "Note effects\nArpeggiator, chords, echoes… They change the notes on their way to the instrument, while the song plays: what you wrote stays as it is"
            onClicked: types.popup(0, height + 2)
            HMenu {
                id: types
                Instantiator {
                    model: fx.types
                    delegate: HMenuItem { text: modelData.name; onTriggered: fx.add(modelData.type) }
                    onObjectAdded: (i, item) => types.insertItem(i, item)
                    onObjectRemoved: (i, item) => types.removeItem(item)
                }
            }
        }
        Item { Layout.fillWidth: true }
        HButton {
            visible: fx.effects.length > 0
            flat: true
            iconName: "pencil"
            text: "Write to the clips"
            tip: "Write to the clips\nThe notes you hear become the notes of the clips of this track, to be changed one by one. The note effects go away"
            onClicked: fx.writeToClips()
        }
        HButton {
            visible: fx.machines || fx.machine !== ""
            flat: fx.machine === ""
            iconName: "midi"
            text: fx.machine !== "" ? (fx.machine.length > 28 ? "…" + fx.machine.slice(-27) : fx.machine) : "Machine"
            tip: fx.machine !== "" ? "Played by " + fx.machine + "\nThe notes go to this machine and its channel, and the instrument below is silent. Record the machine on an audio track to have its sound in the song" : "Machine\nThe notes play a synth or a drum machine outside the computer, instead of the instrument"
            onClicked: fx.showMachines()
        }
        HButton {
            visible: fx.notesFrom === ""
            flat: true
            iconName: "copy"
            text: fx.layers === 0 ? "Layer" : fx.layers === 1 ? "1 layer" : fx.layers + " layers"
            tip: "Layers\nAnother instrument on the notes of this track: write them once, hear both. Each layer is a track, with its own mix, effects and note effects"
            onClicked: fx.showLayers()
        }
    }

    Rectangle {
        visible: bar.open !== null
        Layout.fillWidth: true
        Layout.leftMargin: 12
        Layout.rightMargin: 12
        Layout.bottomMargin: 2
        implicitHeight: settings.implicitHeight + 20
        radius: 10
        color: Theme.dark ? Qt.darker(Theme.panel, 1.08) : Qt.darker(Theme.panel, 1.02)
        border.width: 1
        border.color: Theme.border
        ColumnLayout {
            id: settings
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            anchors.margins: 10
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                PresetPicker {
                    visible: bar.open !== null && bar.open.known
                    Layout.preferredWidth: 340
                    kind: bar.open ? bar.open.name : ""
                    prefix: bar.open ? knobs.prefix : ""
                }
                Item { Layout.fillWidth: true }
                HButton { flat: true; text: "Remove"; tip: "Remove this note effect"; onClicked: fx.remove(fx.current) }
                HIconButton { iconName: "up"; tip: "Hide the settings"; onClicked: fx.current = 0 }
            }
            ParamModules {
                id: knobs
                readonly property string prefix: "nf/" + bar.trackId + "/" + fx.current + "/"
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, bar.room * 0.42)
                params: bar.open ? Params.noteEffectParams(bar.open.type, prefix) : []
            }
        }
    }
    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
}
