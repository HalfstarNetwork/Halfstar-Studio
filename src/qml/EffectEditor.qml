// Parameters of the mixer's selected effect: presets, then modules of controls
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Item {
    id: editor
    readonly property var effect: {
        for (const e of Mixer.effects) if (e.uid === Mixer.currentEffect) return e
        return null
    }
    readonly property string prefix: "fx/" + Mixer.trackId + "/" + Mixer.currentEffect + "/"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10
        visible: editor.effect && !editor.effect.vst
        PresetPicker {
            Layout.fillWidth: true
            kind: editor.effect ? editor.effect.kind : ""
            prefix: editor.prefix
        }
        Text {
            visible: editor.effect && editor.effect.type === 1 /* Compressor */
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: "Sidechain: enter the kick's track number (shown on its mixer strip) so this track ducks on every kick."
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize - 0.5
            color: Theme.textDim
        }
        ParamModules {
            Layout.fillWidth: true
            Layout.fillHeight: true
            params: editor.effect && !editor.effect.vst ? Params.effectParams(editor.effect.type, editor.prefix) : []
        }
    }
    HButton {
        visible: editor.effect && editor.effect.vst
        x: 12; y: 12
        text: "Open plugin editor"
        tip: "Open plugin editor\nThe window of this VST3 plugin"
        onClicked: Mixer.openPluginEditor(Mixer.currentEffect)
    }
}
