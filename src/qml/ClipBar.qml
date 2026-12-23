// Settings of the picked clips, under the arrangement
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: bar
    property var canvas
    property bool showTakes: true         // one above the other, over this bar
    implicitHeight: 52
    color: Theme.panel
    Rectangle { width: parent.width; height: 1; color: Theme.border }

    Text {
        anchors.verticalCenter: parent.verticalCenter
        x: 14
        width: parent.width - 28
        visible: Clips.count === 0
        elide: Text.ElideRight
        text: "Click a clip to see its settings  ·  Shift+click or the arrow tool: several  ·  Ctrl+drag: copy  ·  Alt+edge: stretch  ·  Ctrl+C / Ctrl+V  ·  Shift+M: mute  ·  Shift+S: split at the playhead"
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 0.5
    }
    RowLayout {
        visible: Clips.count > 0
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 10
        // colour
        Rectangle {
            implicitWidth: 26; implicitHeight: 26; radius: 4
            color: Clips.color
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, 0.3)
            MouseArea { id: colourArea; anchors.fill: parent; hoverEnabled: true; Component.onCompleted: Pointers.use(this, "pointer"); onClicked: swatches.open() }
            Tip { text: "Colour of the clip"; on: colourArea.containsMouse && !swatches.visible }
            T.Popup {
                id: swatches
                y: -height - 6
                padding: 8
                background: MenuSurface {}
                contentItem: Column {
                    spacing: 6
                    Grid {
                        columns: 6; spacing: 4
                        Repeater {
                            model: Clips.palette
                            Rectangle {
                                width: 24; height: 24; radius: 4; color: modelData
                                MouseArea { anchors.fill: parent; Component.onCompleted: Pointers.use(this, "pointer"); onClicked: { Clips.setColor(modelData); swatches.close() } }
                            }
                        }
                    }
                    HButton { text: "Same as the track"; flat: true; onClicked: { Clips.setColor(""); swatches.close() } }
                }
            }
        }
        ColumnLayout {
            spacing: 1
            HTextField {
                visible: Clips.count === 1 && Clips.type !== "automation"
                implicitWidth: 150; implicitHeight: 24
                text: Clips.name
                onEditingFinished: { Clips.name = text; bar.canvas.forceActiveFocus() }
            }
            Text { visible: Clips.count > 1; text: Clips.count + " clips"; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
            Text { visible: Clips.count === 1; text: Clips.place; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 2 }
        }
        Rectangle { implicitWidth: 1; Layout.fillHeight: true; Layout.topMargin: 10; Layout.bottomMargin: 10; color: Theme.border }

        ValueBox { visible: Clips.type === "notes"; label: "Transpose"; tip: "Moves every note, in semitones. 12 = one octave"; value: Clips.transpose; from: -48; to: 48; signed: true; suffix: " st"; onEdited: (v, done) => Clips.set("transpose", v, done) }
        HComboBox {
            visible: Clips.takes > 1 && !bar.showTakes
            implicitWidth: 124
            model: Array.from({ length: Clips.takes }, (_, i) => "Take " + (i + 1) + " / " + Clips.takes)
            currentIndex: Clips.take
            onActivated: (i) => { Clips.take = i; bar.canvas.forceActiveFocus() }
            tip: "Take\nEach pass of the loop while you recorded"
        }
        HIconButton { visible: Clips.takes > 1; iconName: "takes"; checkable: true; checked: bar.showTakes; tip: "Takes\nAll of them, one above the other: drag across the best of each"; onClicked: bar.showTakes = checked }
        // In a narrow window, what can also be done on the clip or in the Sound menu makes room
        ValueBox { visible: Clips.type === "audio"; label: "Gain"; tip: "Volume of this clip only"; value: Clips.gain; from: -60; to: 12; step: 0.5; decimals: 1; signed: true; suffix: " dB"; onEdited: (v, done) => Clips.set("gain", v, done) }
        ValueBox { visible: Clips.type === "audio"; label: "Pitch"; tip: "Changes the pitch without changing the length"; value: Clips.pitch; from: -24; to: 24; signed: true; suffix: " st"; onEdited: (v, done) => Clips.set("pitch", v, done) }
        ValueBox { visible: Clips.type === "audio" && bar.width > 980; label: "Fade in"; tip: "The sound comes in little by little"; value: Clips.fadeIn; from: 0; to: 64; step: 0.25; decimals: 2; suffix: " beat"; implicitWidth: 78; onEdited: (v, done) => Clips.set("fadeIn", v, done) }
        ValueBox { visible: Clips.type === "audio" && bar.width > 980; label: "Fade out"; tip: "The sound goes away little by little"; value: Clips.fadeOut; from: 0; to: 64; step: 0.25; decimals: 2; suffix: " beat"; implicitWidth: 78; onEdited: (v, done) => Clips.set("fadeOut", v, done) }
        HCheckBox { visible: Clips.type === "audio"; text: bar.width > 960 ? "Volume line" : "Line"; tip: "Volume line\nA line on the clip, to turn up a word or turn down a breath, before the effects of the track. Click it to add points"; checked: Clips.volumeLine; onToggled: Clips.volumeLine = checked }
        HCheckBox { visible: Clips.type === "audio"; text: "Follow tempo"; tip: "Follow tempo\nStretches the audio to stay in time with the project"; checked: Clips.tempoSync; onToggled: Clips.tempoSync = checked }

        ValueBox { visible: Clips.type === "audio" && Clips.tempoSync && bar.width > 800; label: "Loop tempo"; tip: "The tempo the loop was made at: it is stretched from there to the tempo of the project"; value: Clips.tempo; from: 40; to: 300; defaultValue: Clips.tempo; decimals: 1; suffix: " BPM"; implicitWidth: 86; onEdited: (v, done) => Clips.set("tempo", v, done) }
        HButton {
            visible: Clips.type === "audio"
            iconName: "wave"
            text: bar.width > 1040 ? "Sound" : ""
            tip: soundMenu.visible ? "" : "Sound\nTempo, key, reverse, slices, notes"
            onClicked: soundMenu.popup(0, -soundMenu.implicitHeight - 4)
            HMenu {
                id: soundMenu
                property var guides: []
                onAboutToShow: guides = Clips.guides()
                T.Action { text: "Find the tempo"; onTriggered: Clips.findTempo() }
                T.Action { text: "Half the tempo"; enabled: Clips.tempoSync; onTriggered: Clips.set("tempo", Clips.tempo / 2, true) }
                T.Action { text: "Double the tempo"; enabled: Clips.tempoSync; onTriggered: Clips.set("tempo", Clips.tempo * 2, true) }
                T.Action { text: "Set the project to this tempo"; enabled: Clips.tempoSync; onTriggered: Clips.useTempoForProject() }
                HMenu {
                    title: "The song follows it"
                    T.Action { text: "Find its beats"; onTriggered: Clips.songFollows() }
                    HMenuSeparator {}
                    T.Action { text: "The bars begin one beat later"; onTriggered: Clips.songFollows("later") }
                    T.Action { text: "The bars begin half a beat later"; onTriggered: Clips.songFollows("off") }
                    T.Action { text: "Count half as fast"; onTriggered: Clips.songFollows("half") }
                    T.Action { text: "Count twice as fast"; onTriggered: Clips.songFollows("twice") }
                }
                HMenuSeparator {}
                T.Action { text: "Tune to the project"; onTriggered: Clips.tuneToProject() }
                T.Action { text: "Use its key for the project"; onTriggered: Clips.useKeyForProject() }
                HMenuSeparator {}
                HMenu {
                    title: "Tighten the timing"
                    T.Action { text: "To sixteenths"; onTriggered: Clips.tighten(24, 1) }
                    T.Action { text: "To sixteenths, halfway (more natural)"; onTriggered: Clips.tighten(24, 0.5) }
                    T.Action { text: "To sixteenth triplets"; onTriggered: Clips.tighten(16, 1) }
                    T.Action { text: "To eighths"; onTriggered: Clips.tighten(48, 1) }
                    T.Action { text: "To eighth triplets"; onTriggered: Clips.tighten(32, 1) }
                    T.Action { text: "To beats"; onTriggered: Clips.tighten(96, 1) }
                    HMenuSeparator {}
                    T.Action { text: "As it was recorded"; onTriggered: Clips.tighten(0, 0) }
                }
                HMenu {
                    id: guideMenu
                    title: "Follow the timing of"
                    enabled: guideList.count > 0
                    Instantiator {
                        id: guideList
                        model: soundMenu.guides
                        delegate: HMenuItem { text: modelData.name; onTriggered: Clips.follow(modelData.track) }
                        onObjectAdded: (i, o) => guideMenu.insertItem(i, o)
                        onObjectRemoved: (i, o) => guideMenu.removeItem(o)
                    }
                }
                T.Action { text: "Reverse"; onTriggered: Clips.reverse() }
                T.Action { text: "Normalize the volume"; onTriggered: Clips.normalize() }
                T.Action { text: "Slice to a new sampler track"; onTriggered: Clips.sliceToSampler() }
                T.Action { text: "Remove the silences"; onTriggered: Clips.removeSilences() }
                Instantiator {
                    model: Plugins.actions("audioclip")
                    delegate: HMenuItem { text: modelData.text; onTriggered: Plugins.run(modelData.index) }
                    onObjectAdded: (i, o) => soundMenu.addItem(o)
                    onObjectRemoved: (i, o) => soundMenu.removeItem(o)
                }
            }
        }

        HButton { visible: Clips.type === "notes" && Clips.count === 1; iconName: "piano"; text: "Edit notes"; tip: "Edit notes\nOpens the clip in the Piano roll"; onClicked: Clips.open() }
        HButton { visible: Clips.linked; iconName: "link"; text: "Make unique"; tip: "Make unique\nThis clip shares its notes with copies: editing one changes them all. Gives it notes of its own"; onClicked: Clips.makeUnique() }
        Item { Layout.fillWidth: true }
        HIconButton { iconName: "mute"; checkable: true; checked: Clips.muted; tip: "Mute  (Shift+M)\nThe clip stays but is not heard"; onClicked: Clips.muted = checked }
        HIconButton { iconName: "scissors"; tip: "Split  (Shift+S)\nCuts the clip in two at the playhead"; onClicked: bar.canvas.splitAtPlayhead() }
        HIconButton { visible: Clips.count > 1 && Clips.type === "audio"; iconName: "crossfade"; tip: "Crossfade  (Shift+X)\nClips that touch or overlap melt into one another"; onClicked: Clips.crossfade() }
        HIconButton { visible: Clips.count > 1 && Clips.type !== "automation"; iconName: "link"; tip: "Join  (Shift+J)\nMakes one clip of the selected ones, on each track"; onClicked: Clips.join() }
        HIconButton { iconName: "copy"; tip: "Duplicate  (Ctrl+D)\nA linked copy right after"; onClicked: bar.canvas.duplicateSelected(true) }
        HIconButton { iconName: "trash"; tip: "Delete  (Del)"; onClicked: bar.canvas.deleteSelected() }
    }
}
