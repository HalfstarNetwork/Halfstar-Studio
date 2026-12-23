// What a control does, shown when the mouse stays on it. Put it inside the control.
//   Tip { text: "Swing\nDelays every other step"; on: control.hovered }
import QtQuick
import Halfstar.Core

Item {
    id: tip
    property string text
    property bool on: false
    // Once the control is used, not before the mouse comes back: it would cover what a button has just opened
    property bool used: false
    readonly property bool down: parent !== null && parent.down === true
    readonly property bool hovered: parent !== null && parent.hovered === true
    onDownChanged: if (down) used = true
    // (a menu that opens takes the hover away for an instant)
    onHoveredChanged: if (hovered) gone.stop(); else gone.restart()
    Timer { id: gone; interval: 200; onTriggered: tip.used = false }
    readonly property string wanted: on && !used ? text : ""
    anchors.fill: parent
    onWantedChanged: if (wanted !== "") Hints.enter(tip, wanted); else Hints.leave(tip)
    Component.onDestruction: Hints.leave(tip)
}
