// Loudness of the song on the master: now (3 seconds), since the start, and the highest peak
import QtQuick
import QtQuick.Layouts
import Halfstar.Core

RowLayout {
    id: meter
    property var values: Mixer.loudness()
    spacing: 0
    Timer { interval: 200; repeat: true; running: meter.visible; onTriggered: meter.values = Mixer.loudness() }

    component Value: Item {
        id: cell
        property string label
        property string value
        property string unit
        property string tip
        property bool alert: false
        Layout.fillWidth: true
        implicitHeight: 40
        HoverHandler { id: hover }
        Tip { text: cell.tip; on: hover.hovered }
        Column {
            anchors.centerIn: parent
            spacing: 1
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: cell.label; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 2 }
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: cell.value + " " + cell.unit; color: cell.alert ? "#e5484d" : Theme.text; font.family: Theme.monoFamily; font.pointSize: Theme.fontSize }
        }
    }
    Value { label: "Now"; value: meter.values.now; unit: "LUFS"; tip: "Loudness now\nWhat the ear perceives, over the last 3 seconds" }
    Value { label: "Song"; value: meter.values.song; unit: "LUFS"; tip: "Loudness of the song\nSince you pressed Play, silences left out. Streaming services turn songs down to about −14 LUFS; many beats are around −9" }
    Value { label: "Peak"; value: meter.values.peak; unit: "dB"; alert: meter.values.over; tip: "True peak\nThe highest level since you pressed Play, between the samples too. Over 0 dB the sound distorts; keep −1 dB for MP3 and streaming" }
}
