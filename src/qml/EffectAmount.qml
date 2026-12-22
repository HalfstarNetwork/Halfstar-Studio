// How much of an effect is heard, and what part of the sound goes through it
import QtQuick
import QtQuick.Layouts
import Halfstar.Core

RowLayout {
    id: row
    property var effect: null
    property string prefix
    readonly property int part: effect ? effect.part : 0
    spacing: 6
    Knob { compact: true; paramId: row.effect ? row.prefix + "amount" : ""; label: "Amount" }
    ToolLabel { text: "Amount" }
    Item { Layout.fillWidth: true }
    ToolLabel { text: "On" }
    HComboBox {
        Layout.fillWidth: true
        Layout.maximumWidth: 150
        model: ["Everything", "Middle", "Sides", "Low notes", "High notes"]
        currentIndex: row.part
        tip: "What the effect works on\nThe rest of the sound goes beside it, untouched. Middle: what is the same on both sides, like a voice or a kick. Sides: what is different, like wide keys or a room. Low or High notes: under or over the frequency you choose"
        onActivated: (i) => { const uid = row.effect.uid; Qt.callLater(() => Mixer.setEffectPart(uid, i)) }     // the list is made again
    }
    Knob { compact: true; visible: row.part >= 3; paramId: row.effect && row.part >= 3 ? row.prefix + "split" : ""; label: "Split" }
}
