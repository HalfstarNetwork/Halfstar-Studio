// Instrument tab: presets, sample and actions, then the instrument's controls
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    property int trackId
    signal removed()
    readonly property string title: inst.name
    color: Theme.panel

    // The editor of a VST plugin, in this page. It looks by itself whether it can be there
    PluginEditor {
        id: editor
        parent: place.contentItem
        x: Math.round(Math.max(0, (place.width - width) / 2))
        y: Math.round(Math.max(0, (place.height - height) / 2))
        width: implicitWidth
        height: implicitHeight
        trackId: panel.trackId
        frame: place
        wanted: inst.exists && inst.type === "vst3" && panel.inside
    }
    property bool inside: Prefs.pluginsInside
    PluginSettings { id: vst; prefix: editor.shown ? "tr/" + panel.trackId + "/v/" : "" }
    InstrumentController { id: inst; trackId: panel.trackId; onExistsChanged: if (!exists) panel.removed() }
    Connections { target: Params; function onParamEdited(id) { inst.onParamEdited(id); wave.update() } }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Toolbar {
            Layout.fillWidth: true
            Rectangle { implicitWidth: 4; implicitHeight: 18; radius: 2; color: inst.color }
            Text { text: inst.name; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 0.5; font.weight: Font.DemiBold }
            ToolLabel { text: inst.subtitle }
            Knob { Layout.leftMargin: 8; compact: true; visible: inst.exists; paramId: inst.exists ? "tr/" + panel.trackId + "/bend" : ""; label: "Pitch bend" }
            ToolLabel { visible: inst.exists; text: "Bend" }
            Item { Layout.fillWidth: true }
            PresetPicker {
                visible: inst.presetKind !== ""
                Layout.preferredWidth: 340
                kind: inst.presetKind
                prefix: inst.prefix
            }
            HButton { visible: inst.type === "sampler"; text: "Load sample…"; tip: "Load sample\nReplaces the sound of this sampler by a file"; onClicked: inst.loadSampleDialog() }
            HButton {
                visible: inst.type === "sampler"
                text: "Edit sound"
                tip: "Edit sound\nCrop, normalize, find its note. Always done on a copy: the original file is kept"
                onClicked: soundMenu.popup(0, height + 2)
                HMenu {
                    id: soundMenu
                    T.Action { text: "Tune: find the note it plays"; onTriggered: inst.findNote() }
                    HMenuSeparator {}
                    T.Action { text: "Crop to Start – End"; onTriggered: inst.editSound("crop") }
                    T.Action { text: "Remove the silence at both ends"; onTriggered: inst.editSound("trim") }
                    T.Action { text: "Normalize the volume"; onTriggered: inst.editSound("normalize") }
                }
            }
            HButton {
                visible: inst.type === "sampler"
                text: "Slices → loop"
                onClicked: inst.slicesToLoop()
                tip: "Slices to loop\nWrites the notes that play the slices into the clip on the loop section: a loop keeps its rhythm, other sounds get one slice per step"
            }
            HButton {
                visible: inst.givenSound.title !== undefined
                iconName: "folder"
                text: !visible ? "" : inst.givenSound.file ? inst.givenSound.name + (inst.givenSound.lost ? "  (missing)" : "") : inst.givenSound.title + "…"
                tip: visible ? inst.givenSound.title + "\n" + inst.givenSound.tip + ". Click to choose a file, or drop a sound on this tab" : ""
                onClicked: inst.chooseSound()
            }
            HIconButton { visible: inst.givenSound.title !== undefined && inst.givenSound.file !== ""; iconName: "win-close"; tip: "Without this sound\nBack to the sound of the instrument itself"; onClicked: inst.giveSound("") }
            HIconButton { visible: presets.visible; iconName: "left"; tip: "Previous preset"; enabled: inst.bankPreset > 0; onClicked: inst.bankPreset = inst.bankPreset - 1 }
            HComboBox {
                id: presets
                visible: inst.type === "soundfont" && inst.bankPresets.length > 1
                Layout.preferredWidth: 280
                tip: "Preset\nThe instruments that this file holds"
                model: visible ? inst.bankPresets : []
                currentIndex: inst.bankPreset
                onModelChanged: currentIndex = Qt.binding(() => inst.bankPreset)
                onActivated: (i) => inst.bankPreset = i
            }
            HIconButton { visible: presets.visible; iconName: "right"; tip: "Next preset"; enabled: inst.bankPreset + 1 < inst.bankPresets.length; onClicked: inst.bankPreset = inst.bankPreset + 1 }
            HButton { visible: inst.type === "soundfont"; primary: inst.bankPresets.length === 0; text: "Load a file…"; tip: "Load a SoundFont\nPlays the instruments of an .sf2, .sf3 or .sfz file"; onClicked: inst.loadBankDialog() }
            HButton { visible: inst.type === "soundfont"; text: "From recordings…"; tip: "Make an instrument from recordings\nChoose sounds that each play one note: it is heard, and they are spread on the keyboard. Drums get one key each"; onClicked: inst.makeBank() }
            HButton { visible: inst.type === "vst3" && !editor.shown; primary: true; text: "Open " + inst.pluginName + " editor"; onClicked: inst.openPluginEditor() }
            // What the page of a plugin offers besides its editor
            HIconButton { visible: vstPrograms.visible; iconName: "left"; tip: "Previous sound"; enabled: vst.program > 0; onClicked: vst.program = vst.program - 1 }
            HComboBox {
                id: vstPrograms
                visible: editor.shown && vst.programs.length > 1
                Layout.preferredWidth: 220
                tip: "Sounds of the plugin\nThe ones it came with. Its settings are replaced"
                model: vst.programs
                currentIndex: vst.program
                onModelChanged: currentIndex = Qt.binding(() => vst.program)
                onActivated: (i) => vst.program = i
            }
            HIconButton { visible: vstPrograms.visible; iconName: "right"; tip: "Next sound"; enabled: vst.program + 1 < vst.programs.length; onClicked: vst.program = vst.program + 1 }
            HButton { visible: editor.shown && vst.lastMoved !== ""; text: "Automate “" + (vst.lastMoved.length > 20 ? vst.lastMoved.slice(0, 19) + "…" : vst.lastMoved) + "”"; tip: "Automate the last knob you moved\nIt gets a lane under the track, in the Arrangement"; onClicked: vst.automateLastMoved() }
            HButton { visible: editor.shown && vst.outputs > 0; text: "Outputs"; iconName: "mixer"; tip: "Outputs\nGive a sound of this plugin a track of its own, with its fader and its effects: the snare of a drum machine, for example"; onClicked: vst.showOutputs() }
            HButton { visible: editor.shown; text: "Own window"; tip: "In its own window\nThe editor of the plugin leaves this page, and comes back when its window is closed"; onClicked: editor.openApart() }
        }

        NoteEffectsBar { trackId: panel.trackId; room: panel.height; visible: inst.exists; Layout.fillWidth: true }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: stage.visible ? 0 : 12
            spacing: 10
            WaveformItem {
                id: wave
                visible: inst.type === "sampler"
                trackId: panel.trackId
                Layout.fillWidth: true
                Layout.preferredHeight: 160
            }
            Text {
                visible: inst.hint !== ""
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: inst.hint
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize - 0.5
            }
            RowLayout {
                visible: waves.count > 0
                Layout.fillWidth: true
                spacing: 8
                Repeater {
                    id: waves
                    model: inst.exists && inst.type !== "vst3" && inst.type !== "pads" ? Params.waves(inst.typeIndex) : []
                    WaveShape {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 420
                        Layout.preferredHeight: Math.min(150, panel.height * 0.28)
                        instrument: inst.typeIndex
                        prefix: inst.prefix
                        which: index
                        position: modelData.position
                        name: modelData.name
                    }
                }
                Item { Layout.fillWidth: true }
            }
            SoundMap {
                id: map
                readonly property var places: inst.exists && inst.givenSound.title !== undefined ? Params.soundMap(inst.typeIndex) : ({})
                visible: places.position !== undefined
                Layout.fillWidth: true
                Layout.preferredHeight: 150
                trackId: visible ? panel.trackId : 0
                position: visible ? places.position : -1
                spread: visible ? places.spread : -1
            }
            Loader {
                active: inst.type === "pads"
                visible: active
                Layout.fillWidth: true
                Layout.fillHeight: true
                sourceComponent: PadsPanel { trackId: panel.trackId; trackColor: inst.color }
            }
            ParamModules {
                visible: inst.type !== "vst3" && inst.type !== "pads"
                Layout.fillWidth: true
                Layout.fillHeight: true
                params: inst.exists && inst.type !== "vst3" && inst.type !== "pads" ? Params.instrumentParams(inst.typeIndex, inst.prefix) : []
            }
            // Nothing but the plugin: as large as it can be, with its own proportions
            Item {
                id: stage
                visible: editor.wanted && !editor.apart && !editor.failed
                Layout.fillWidth: true
                Layout.fillHeight: true
                Flickable {
                    id: place
                    readonly property bool tall: editor.implicitHeight > stage.height + 1       // one that cannot be made smaller
                    readonly property bool wide: editor.implicitWidth > stage.width + 1
                    // What the plugin draws is above everything: the scroll bars are beside it
                    anchors { fill: parent; rightMargin: tall ? 12 : 0; bottomMargin: wide ? 12 : 0 }
                    contentWidth: Math.max(width, editor.implicitWidth)
                    contentHeight: Math.max(height, editor.implicitHeight)
                    boundsBehavior: Flickable.StopAtBounds
                    interactive: false
                    T.ScrollBar.vertical: HScrollBar { parent: stage; anchors { right: parent.right; top: parent.top; bottom: place.bottom } visible: place.tall }
                    T.ScrollBar.horizontal: HScrollBar { parent: stage; anchors { left: parent.left; right: place.right; bottom: parent.bottom } visible: place.wide }
                }
            }
            PluginKnobs {
                visible: inst.type === "vst3" && !stage.visible
                Layout.fillWidth: true
                Layout.fillHeight: true
                prefix: inst.exists && inst.type === "vst3" ? "tr/" + panel.trackId + "/v/" : ""
            }
        }
    }
    DropArea {
        anchors.fill: parent
        enabled: inst.type === "sampler" || inst.type === "soundfont" || inst.givenSound.title !== undefined
        keys: ["text/uri-list"]
        onDropped: (drop) => {
            if (drop.urls.length && inst.type === "sampler") inst.loadSample(drop.urls[0].toString())
            else if (drop.urls.length && inst.type === "soundfont") inst.loadBank(drop.urls[0].toString())
            else if (drop.urls.length) inst.giveSound(drop.urls[0].toString())
            drop.accept()
        }
    }
}
