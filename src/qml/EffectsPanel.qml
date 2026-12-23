// Effects and routing of the selected track (right side of the mixer)
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    color: Theme.panel
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Text {
            Layout.margins: 12
            Layout.bottomMargin: 6
            text: "Effects · " + Mixer.trackName
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize + 0.5
            font.weight: Font.DemiBold
            color: Theme.text
        }

        // Routing
        ColumnLayout {
            visible: !Mixer.isMaster
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            spacing: 6
            RowLayout {
                spacing: 8
                Text { text: "Output"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; color: Theme.textDim }
                HComboBox {
                    Layout.fillWidth: true
                    model: Mixer.outputs
                    textRole: "name"
                    currentIndex: Mixer.outputIndex
                    onActivated: (i) => Mixer.setOutput(i)
                    tip: "Output\nWhere the track goes: straight to the master, or through a bus to treat several tracks together. Nowhere: the track is not heard, but still drives the sidechain of the others (put it in solo to listen to it)"
                }
                HButton {
                    text: "Send"
                    tip: "Send\nAlso sends a part of the track to a bus, for example one reverb shared by several tracks"
                    iconName: "plus"
                    enabled: Mixer.sendTargets.length > 0
                    onClicked: sendMenu.popup()
                    HMenu {
                        id: sendMenu
                        Instantiator {
                            model: Mixer.sendTargets
                            delegate: HMenuItem { text: modelData.name; onTriggered: Mixer.addSend(modelData.id) }
                            onObjectAdded: (i, o) => sendMenu.insertItem(i, o)
                            onObjectRemoved: (i, o) => sendMenu.removeItem(o)
                        }
                    }
                }
            }
            RowLayout {
                spacing: 8
                Text { text: "Timing"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; color: Theme.textDim; Layout.fillWidth: true }
                ValueBox {
                    bare: true
                    label: "Timing of the track"
                    tip: "A little after the others, for a snare that drags or a bass that waits for the kick, or before them, below zero. The notes and the clips stay where they are"
                    value: Mixer.delay
                    from: -100; to: 100; step: 1; signed: true; suffix: " ms"
                    onEdited: (v, done) => Mixer.setDelay(v, done)
                }
            }
            Repeater {
                model: Mixer.sends
                RowLayout {
                    spacing: 8
                    Knob { compact: true; paramId: modelData.param }      // right-click: automate it, for a word that goes to the echo
                    Text { text: "→ " + modelData.name; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; color: Theme.textDim; Layout.fillWidth: true; elide: Text.ElideRight }
                    StripToggle {
                        implicitWidth: 34
                        text: "Pre"
                        checked: modelData.pre
                        tip: "Before the fader\nThe bus gets the same sound wherever the fader of the track is: turn it down to hear only the reverb. The pan is left out too; a mute still silences it"
                        onToggled: { const bus = modelData.target, on = checked; Qt.callLater(() => Mixer.setSendBeforeFader(bus, on)) }    // the list is made again
                    }
                    HIconButton { iconName: "trash"; tip: "Remove this send"; onClicked: Mixer.removeSend(modelData.target) }
                }
            }
        }
        Rectangle { Layout.fillWidth: true; Layout.topMargin: 10; implicitHeight: 1; color: Theme.border; visible: !Mixer.isMaster }

        // equalizers and filters show it behind their curve
        Spectrum { id: spectrum; visible: !Mixer.effects.some(e => e.uid === Mixer.currentEffect && ["eq", "filter", "bands"].indexOf(e.graph) >= 0); Layout.fillWidth: true; Layout.preferredHeight: panel.height > 620 ? 104 : 72 }
        RowLayout {
            visible: spectrum.visible && !Mixer.isMaster && Mixer.otherTracks.length > 1
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.topMargin: 4
            Layout.bottomMargin: 4
            spacing: 6
            HComboBox {
                Layout.fillWidth: true
                model: Mixer.otherTracks
                textRole: "name"
                currentIndex: Math.max(0, Mixer.otherTracks.findIndex(t => t.id === spectrum.against))
                onActivated: (i) => spectrum.against = Mixer.otherTracks[i].id
                tip: "Another track\nIts sound is drawn over this one, dashed. Red: it covers this track there, and neither is heard well"
            }
            HButton {
                visible: spectrum.against > 0
                enabled: spectrum.crowded
                text: "Make room"
                tip: "Make room\nThe other track steps back in the red places, only while this one plays: a Dynamic EQ is added to it, to change as you like"
                onClicked: spectrum.makeRoom()
            }
        }
        LoudnessMeter { visible: Mixer.isMaster; Layout.fillWidth: true }
        ReferenceBar { visible: Mixer.isMaster; Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8; Layout.bottomMargin: 6 }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
        RowLayout {
            visible: Mixer.frozen
            Layout.fillWidth: true
            Layout.margins: 10
            Layout.bottomMargin: 0
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "This track is frozen: it plays a recording of itself. Changing its effects unfreezes it."
                color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5
            }
            HButton { text: "Unfreeze"; onClicked: Mixer.unfreeze() }
        }
        // Effect chain
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 8
            spacing: 2
            HButton { text: "Effect"; iconName: "plus"; tip: "Add an effect\nEffects are applied from top to bottom"; flat: true; onClicked: Mixer.showAddEffectMenu() }
            HButton { text: "Chains"; iconName: "link"; tip: "Effect chains\nReady-made effects for a voice, drums, a bass or the master, and your own. Also copies the effects of a track to another"; flat: true; onClicked: Mixer.showChainMenu() }
            Item { Layout.fillWidth: true }
            HButton {
                visible: Mixer.effects.length > 0
                flat: !Mixer.bare
                primary: Mixer.bare
                text: "Bare"
                tip: "The track without its effects\nAs loud as with them, once it has been heard: is it better, or was it only louder? Exports keep the effects"
                onClicked: Mixer.bare = !Mixer.bare
            }
            Text { text: Mixer.effects.length + " / " + Mixer.maxEffects; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1; color: Theme.textDim; Layout.rightMargin: 6 }
        }
        HListView {
            id: chain
            Layout.fillWidth: true
            Layout.leftMargin: 8
            // the chain scrolls when it is long, the settings below always keep room
            Layout.preferredHeight: Math.min(contentHeight, Math.max(32 * 4, panel.height * 0.36))
            visible: count > 0
            model: Mixer.effects
            // the model is rebuilt after each edit: stay where we were, and show what was just added
            property real keepY: 0
            onContentYChanged: if (moved) keepY = contentY
            property bool moved: false
            onModelChanged: Qt.callLater(reveal)
            function reveal() {
                const i = Mixer.effects.findIndex(e => e.uid === Mixer.currentEffect)
                moved = false
                contentY = Math.max(0, Math.min(keepY, contentHeight - height))
                if (i >= 0) positionViewAtIndex(i, ListView.Contain)
                moved = true
                keepY = contentY
            }
            // Where a dragged effect would go: before the one at this place
            property int gap: -1
            Rectangle {
                parent: chain.contentItem
                visible: chain.gap >= 0
                z: 2
                y: chain.gap * (32 + chain.spacing) - chain.spacing / 2 - 1
                width: chain.width - 8
                height: 2
                color: Theme.accent
            }
            delegate: Rectangle {
                id: effectRow
                opacity: grab.moving ? 0.55 : 1
                width: chain.width - 8
                implicitHeight: 32
                radius: 5
                color: Mixer.currentEffect === modelData.uid ? Theme.selection : rowHover.hovered ? Theme.hover : "transparent"
                HoverHandler { id: rowHover }
                MouseArea {
                    id: grab
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    preventStealing: true
                    onMovingChanged: Pointers.use(this, moving ? "grabbing" : "grab")
                    Component.onCompleted: Pointers.use(this, "grab")
                    property bool moving: false
                    property real from: 0
                    onPressed: (m) => { from = m.y; if (m.button === Qt.LeftButton) Mixer.currentEffect = modelData.uid }
                    onPositionChanged: (m) => {
                        if (!(pressedButtons & Qt.LeftButton)) return
                        if (Math.abs(m.y - from) > 6) moving = true
                        if (moving) chain.gap = Math.max(0, Math.min(chain.count, Math.round(mapToItem(chain.contentItem, 0, m.y).y / (32 + chain.spacing))))
                    }
                    // the list is rebuilt by the edit: let this handler finish first
                    onReleased: (m) => {
                        const uid = modelData.uid, to = chain.gap
                        if (m.button === Qt.RightButton) Qt.callLater(() => Mixer.showEffectMenu(uid))
                        else if (moving) Qt.callLater(() => Mixer.placeEffect(uid, to))
                        moving = false
                        chain.gap = -1
                    }
                    onCanceled: { moving = false; chain.gap = -1 }
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 4
                    spacing: 6
                    HCheckBox { checked: modelData.enabled; onToggled: Mixer.setEffectEnabled(modelData.uid, checked); tip: "On / bypass\nOff: the sound goes through without this effect" }
                    PluginIcon { Layout.preferredWidth: size; Layout.preferredHeight: size; name: modelData.icon; tint: modelData.color; opacity: modelData.enabled ? 1 : 0.4 }
                    Text { Layout.fillWidth: true; text: modelData.name + (modelData.part ? "  ·  " + ["", "middle", "sides", "low", "high"][modelData.part] : ""); elide: Text.ElideRight; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; color: modelData.enabled ? Theme.text : Theme.textDim }
                    HButton {
                        visible: rowHover.hovered || modelData.trim !== 0
                        implicitHeight: 24
                        flat: modelData.trim === 0
                        text: modelData.trim === 0 ? "=" : (modelData.trim > 0 ? "+" : "−") + Math.abs(modelData.trim).toFixed(1) + " dB"
                        tip: modelData.trim === 0 ? "Same loudness\nPlay the song, then click: the effect is set as loud as the sound without it, so that on and off can be compared" : "Same loudness: on\nClick to hear the effect as it comes"
                        onClicked: { const uid = modelData.uid; Qt.callLater(() => Mixer.sameLoudness(uid)) }
                    }
                    HIconButton { implicitWidth: 26; implicitHeight: 26; iconName: "up"; iconSize: 13; tip: "Move up\nEffects are applied from top to bottom"; visible: rowHover.hovered; onClicked: Mixer.moveEffect(modelData.uid, -1) }
                    HIconButton { implicitWidth: 26; implicitHeight: 26; iconName: "down"; iconSize: 13; tip: "Move down\nEffects are applied from top to bottom"; visible: rowHover.hovered; onClicked: Mixer.moveEffect(modelData.uid, 1) }
                    HIconButton { implicitWidth: 26; implicitHeight: 26; iconName: "trash"; iconSize: 13; tip: "Remove this effect"; visible: rowHover.hovered; onClicked: Mixer.removeEffect(modelData.uid) }
                }
            }
        }
        Text {
            visible: Mixer.effects.length === 0
            Layout.fillWidth: true
            Layout.margins: 12
            wrapMode: Text.WordWrap
            text: "No effect on this track. Click “Effect” to add one, or drag it here from the Browser."
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize
            color: Theme.textDim
        }
        Rectangle { Layout.fillWidth: true; Layout.topMargin: 8; implicitHeight: 1; color: Theme.border; visible: Mixer.effects.length > 0 }

        // Parameters of the selected effect
        Loader {
            Layout.fillWidth: true
            Layout.fillHeight: true
            active: Mixer.currentEffect >= 0
            sourceComponent: EffectEditor {}
        }
        Item { Layout.fillHeight: true; visible: Mixer.currentEffect < 0 }
    }
}
