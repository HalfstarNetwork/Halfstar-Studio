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
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            PresetPicker {
                Layout.fillWidth: true
                kind: editor.effect ? editor.effect.kind : ""
                prefix: editor.prefix
            }
            HButton {
                text: !editor.effect || !editor.effect.compared ? "A/B" : editor.effect.onB ? "B" : "A"
                primary: editor.effect && editor.effect.compared
                leftPadding: 6; rightPadding: 6
                implicitWidth: 40
                tip: editor.effect && editor.effect.compared
                     ? "Compare\nYou hear settings " + (editor.effect.onB ? "B" : "A") + ". Click to hear the other ones"
                     : "Compare\nKeeps these settings as A and goes to B: change them, then click to hear one, then the other"
                onClicked: Mixer.compareEffect(Mixer.currentEffect)
            }
        }
        EffectAmount { Layout.fillWidth: true; effect: editor.effect; prefix: editor.prefix }
        // The sound that some effects take: click to choose one, or drop it here
        HButton {
            id: sound
            readonly property var given: editor.effect ? editor.effect.sound : ({})
            visible: given.title !== undefined
            Layout.fillWidth: true
            iconName: "folder"
            text: given.title === undefined ? "" : given.file ? given.name + (given.lost ? "  (missing)" : "") : given.title + "…"
            primary: drop.containsDrag
            tip: given.title === undefined ? "" : given.title + "\n" + given.tip + ". Click to choose a file, or drop a sound here"
            onClicked: Mixer.chooseEffectSound(Mixer.currentEffect)
            StudioDropArea {
                id: drop
                anchors.fill: parent
                effects: false
                onItemsDropped: (items) => { if (items.length) Mixer.setEffectSound(Mixer.currentEffect, items[0]) }
            }
        }
        EffectGraph {
            id: graph
            visible: kind !== ""
            Layout.fillWidth: true
            Layout.preferredHeight: kind === "eq" || kind === "filter" || kind === "bands" || kind === "decay" ? Math.min(210, editor.height * 0.45) : kind === "tuner" || kind === "measured" ? Math.min(130, editor.height * 0.4) : kind === "dynamics" ? Math.min(170, editor.height * 0.4) : 90
            effectType: editor.effect && !editor.effect.vst ? editor.effect.type : -1
            prefix: editor.prefix
        }
        RowLayout {
            visible: graph.kind === "eq" && graph.hiddenGroups.length > 0
            Layout.fillWidth: true
            spacing: 8
            Text {
                Layout.fillWidth: true
                text: graph.band >= 0 ? "Band " + (graph.band + 1) : "Click a point to change it, double-click the graph to add one"
                elide: Text.ElideRight
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize
                color: graph.band >= 0 ? Theme.text : Theme.textDim
            }
            HButton { text: "Band"; iconName: "plus"; enabled: graph.canAdd; tip: "Add a band\nOr double-click the graph where you want it"; onClicked: graph.addBand() }
        }
        ParamModules {
            Layout.fillWidth: true
            Layout.fillHeight: true
            hiddenGroups: graph.hiddenGroups
            params: editor.effect && !editor.effect.vst ? Params.effectParams(editor.effect.type, editor.prefix) : []
        }
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10
        visible: editor.effect !== null && editor.effect.vst
        HButton {
            text: "Open plugin editor"
            tip: "Open plugin editor\nThe window of this plugin"
            onClicked: Mixer.openPluginEditor(Mixer.currentEffect)
        }
        EffectAmount { Layout.fillWidth: true; effect: editor.effect; prefix: editor.prefix }
        PluginKnobs {
            Layout.fillWidth: true
            Layout.fillHeight: true
            prefix: editor.effect && editor.effect.vst ? editor.prefix + "v/" : ""
        }
    }
}
