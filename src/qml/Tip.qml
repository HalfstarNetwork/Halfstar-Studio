// What a control does, shown when the mouse stays on it. Put it inside the control.
//   Tip { text: "Swing\nDelays every other step"; on: control.hovered }
import QtQuick
import Halfstar.Core

Item {
    id: tip
    property string text
    property bool on: false
    readonly property string wanted: on ? text : ""
    anchors.fill: parent
    onWantedChanged: if (wanted !== "") Hints.enter(tip, wanted); else Hints.leave(tip)
    Component.onDestruction: Hints.leave(tip)
}
