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

    InstrumentController { id: inst; trackId: panel.trackId; onExistsChanged: if (!exists) panel.removed() }
    Connections { target: Params; function onParamEdited(id) { inst.onParamEdited(id); wave.update() } }
    Connections { target: inst; function onSlicesChanged() { wave.update() } }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Toolbar {
            Layout.fillWidth: true
            Rectangle { implicitWidth: 4; implicitHeight: 18; radius: 2; color: inst.color }
            Text { text: inst.name; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 0.5; font.weight: Font.DemiBold }
            ToolLabel { text: inst.subtitle }
            Item { Layout.fillWidth: true }
            PresetPicker {
                visible: inst.presetKind !== ""
                Layout.preferredWidth: 340
                kind: inst.presetKind
                prefix: inst.prefix
            }
            HButton { visible: inst.type === "sampler"; text: "Load sample…"; onClicked: inst.loadSampleDialog() }
            HButton {
                visible: inst.type === "sampler"
                text: "Slices → loop"
                onClicked: inst.slicesToLoop()
                T.ToolTip.visible: hovered
                T.ToolTip.delay: 600
                T.ToolTip.text: "Writes the slices into the clip on the loop section, one per step"
            }
            HButton { visible: inst.type === "vst3"; primary: true; text: "Open " + inst.pluginName + " editor"; onClicked: inst.openPluginEditor() }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 12
            spacing: 10
            WaveformItem {
                id: wave
                visible: inst.type === "sampler"
                trackId: panel.trackId
                Layout.fillWidth: true
                Layout.preferredHeight: 130
                onSliceClicked: (i) => inst.auditionSlice(i)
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
            ParamModules {
                visible: inst.type !== "vst3"
                Layout.fillWidth: true
                Layout.fillHeight: true
                params: inst.exists && inst.type !== "vst3" ? Params.instrumentParams(inst.typeIndex, inst.prefix) : []
            }
            Text {
                visible: inst.type === "vst3"
                Layout.fillWidth: true
                Layout.fillHeight: true
                verticalAlignment: Text.AlignTop
                wrapMode: Text.WordWrap
                text: "This instrument is a VST3 plugin: its controls are in its own window."
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize
            }
        }
    }
    DropArea {
        anchors.fill: parent
        enabled: inst.type === "sampler"
        keys: ["text/uri-list"]
        onDropped: (drop) => { if (drop.urls.length) inst.loadSample(drop.urls[0].toString()); drop.accept() }
    }
}
