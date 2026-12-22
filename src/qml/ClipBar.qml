// Settings of the picked clips, under the arrangement
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: bar
    property var canvas
    implicitHeight: 52
    color: Theme.panel
    Rectangle { width: parent.width; height: 1; color: Theme.border }

    Text {
        anchors.verticalCenter: parent.verticalCenter
        x: 14
        width: parent.width - 28
        visible: Clips.count === 0
        elide: Text.ElideRight
        text: "Click a clip to see its settings  ·  Shift+click or the arrow tool: several  ·  Ctrl+drag: copy  ·  Ctrl+C / Ctrl+V  ·  Shift+M: mute  ·  Shift+S: split at the playhead"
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
            MouseArea { id: colourArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: swatches.open() }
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
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { Clips.setColor(modelData); swatches.close() } }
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
            visible: Clips.takes > 1
            implicitWidth: 124
            model: Array.from({ length: Clips.takes }, (_, i) => "Take " + (i + 1) + " / " + Clips.takes)
            currentIndex: Clips.take
            onActivated: (i) => { Clips.take = i; bar.canvas.forceActiveFocus() }
            tip: "Take\nEach pass of the loop while you recorded. Cut the clip (Shift+S) and choose another take for each part to keep the best of all"
        }
        // In a narrow window, what can also be done on the clip or in the Sound menu makes room
        ValueBox { visible: Clips.type === "audio"; label: "Gain"; tip: "Volume of this clip only"; value: Clips.gain; from: -60; to: 12; step: 0.5; decimals: 1; signed: true; suffix: " dB"; onEdited: (v, done) => Clips.set("gain", v, done) }
        ValueBox { visible: Clips.type === "audio"; label: "Pitch"; tip: "Changes the pitch without changing the length"; value: Clips.pitch; from: -24; to: 24; signed: true; suffix: " st"; onEdited: (v, done) => Clips.set("pitch", v, done) }
        ValueBox { visible: Clips.type === "audio" && bar.width > 1130; label: "Fade in"; tip: "The sound comes in little by little"; value: Clips.fadeIn; from: 0; to: 64; step: 0.25; decimals: 2; suffix: " beat"; implicitWidth: 78; onEdited: (v, done) => Clips.set("fadeIn", v, done) }
        ValueBox { visible: Clips.type === "audio" && bar.width > 1130; label: "Fade out"; tip: "The sound goes away little by little"; value: Clips.fadeOut; from: 0; to: 64; step: 0.25; decimals: 2; suffix: " beat"; implicitWidth: 78; onEdited: (v, done) => Clips.set("fadeOut", v, done) }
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
                T.Action { text: "Find the tempo"; onTriggered: Clips.findTempo() }
                T.Action { text: "Half the tempo"; enabled: Clips.tempoSync; onTriggered: Clips.set("tempo", Clips.tempo / 2, true) }
                T.Action { text: "Double the tempo"; enabled: Clips.tempoSync; onTriggered: Clips.set("tempo", Clips.tempo * 2, true) }
                T.Action { text: "Set the project to this tempo"; enabled: Clips.tempoSync; onTriggered: Clips.useTempoForProject() }
                HMenuSeparator {}
                T.Action { text: "Tune to the project"; onTriggered: Clips.tuneToProject() }
                T.Action { text: "Use its key for the project"; onTriggered: Clips.useKeyForProject() }
                HMenuSeparator {}
                T.Action { text: "Reverse"; onTriggered: Clips.reverse() }
                T.Action { text: "Normalize the volume"; onTriggered: Clips.normalize() }
                T.Action { text: "Slice to a new sampler track"; onTriggered: Clips.sliceToSampler() }
                Instantiator {
                    model: Plugins.actions("audioclip")
                    delegate: HMenuItem { text: modelData.text; onTriggered: Plugins.run(modelData.index) }
                    onObjectAdded: (i, o) => soundMenu.addItem(o)
                    onObjectRemoved: (i, o) => soundMenu.removeItem(o)
                }
            }
        }

        HButton {
            visible: Clips.type === "audio"
            iconName: "grid"
            text: bar.width > 1160 ? "Quantize" : ""
            primary: Clips.quantize > 0
            tip: gridMenu.visible ? "" : "Quantize\nMoves the hits and the words of the recording to the grid, without changing its pitch"
            onClicked: gridMenu.popup(0, -gridMenu.implicitHeight - 4)
            HMenu {
                id: gridMenu
                Instantiator {
                    model: [ { n: "As it was played", t: 0 }, { n: "To the beats (1/4)", t: 96 }, { n: "1/8", t: 48 }, { n: "1/8 triplets", t: 32 }, { n: "1/16", t: 24 }, { n: "1/16 triplets", t: 16 } ]
                    delegate: HMenuItem { text: modelData.n; checkable: true; checked: Clips.quantize === modelData.t; onTriggered: Clips.setQuantize(modelData.t, Clips.quantizeAmount) }
                    onObjectAdded: (i, o) => gridMenu.insertItem(i, o)
                    onObjectRemoved: (i, o) => gridMenu.removeItem(o)
                }
                HMenuSeparator {}
                Instantiator {
                    model: [ { n: "All the way", p: 100 }, { n: "Three quarters of the way", p: 75 }, { n: "Half way: keeps some of the feel", p: 50 } ]
                    delegate: HMenuItem { text: modelData.n; checkable: true; enabled: Clips.quantize > 0; checked: Clips.quantizeAmount === modelData.p; onTriggered: Clips.setQuantize(Clips.quantize, modelData.p) }
                    onObjectAdded: (i, o) => gridMenu.addItem(o)
                    onObjectRemoved: (i, o) => gridMenu.removeItem(o)
                }
            }
        }

        HButton { visible: Clips.type === "notes" && Clips.count === 1; iconName: "piano"; text: "Edit notes"; tip: "Edit notes\nOpens the clip in the Piano roll"; onClicked: Clips.open() }
        HButton { visible: Clips.linked; iconName: "link"; text: "Make unique"; tip: "Make unique\nThis clip shares its notes with copies: editing one changes them all. Gives it notes of its own"; onClicked: Clips.makeUnique() }
        Item { Layout.fillWidth: true }
        HIconButton { iconName: "mute"; checkable: true; checked: Clips.muted; tip: "Mute  (Shift+M)\nThe clip stays but is not heard"; onClicked: Clips.muted = checked }
        HIconButton { iconName: "scissors"; tip: "Split  (Shift+S)\nCuts the clip in two at the playhead"; onClicked: bar.canvas.splitAtPlayhead() }
        HIconButton { iconName: "copy"; tip: "Duplicate  (Ctrl+D)\nA linked copy right after"; onClicked: bar.canvas.duplicateSelected(true) }
        HIconButton { iconName: "trash"; tip: "Delete  (Del)"; onClicked: bar.canvas.deleteSelected() }
    }
}
