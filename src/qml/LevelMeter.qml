// Horizontal stereo peak meter (flat colour zones)
import QtQuick
import Halfstar.Core

Item {
    id: meter
    property real levelL: 0
    property real levelR: 0
    function pos(v) {   // linear peak -> 0..1 over -60..+6 dB
        if (v <= 0.00001) return 0
        const db = 20 * Math.log(v) / Math.LN10
        return Math.max(0, Math.min(1, (db + 60) / 66))
    }
    Column {
        anchors.fill: parent
        spacing: 1
        Repeater {
            model: [meter.levelL, meter.levelR]
            Rectangle {
                width: meter.width
                height: (meter.height - 1) / 2
                radius: 1
                color: Theme.dark ? Qt.darker(Theme.window, 1.4) : Qt.darker(Theme.panel, 1.12)
                Rectangle {
                    height: parent.height
                    radius: 1
                    width: parent.width * meter.pos(modelData)
                    color: meter.pos(modelData) > 60 / 66 ? "#ff453a" : meter.pos(modelData) > 54 / 66 ? "#ffd60a" : "#30d158"
                }
            }
        }
    }
}
