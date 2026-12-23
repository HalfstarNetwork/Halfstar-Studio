// Small number to drag up or down, or change with the wheel; double-click goes back to the default
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

Item {
    id: box
    property string tip
    property string label
    property real value: 0
    property real from: 0
    property real to: 100
    property real step: 1
    property real defaultValue: 0
    property int decimals: 0
    property string suffix: ""
    property bool signed: false
    property bool bare: false           // the label is only in the hint
    signal edited(real v, bool done)
    implicitWidth: 66
    activeFocusOnTab: true
    Accessible.role: Accessible.SpinBox
    Accessible.name: box.label
    Accessible.description: value.toFixed(decimals) + suffix
    readonly property bool visualFocus: activeFocus
    Keys.onUpPressed: edited(area.clamped(value + step), true)
    Keys.onDownPressed: edited(area.clamped(value - step), true)
    Keys.onDeletePressed: edited(defaultValue, true)
    FocusRing {}
    implicitHeight: bare ? 21 : 36
    Text { visible: !box.bare; text: box.label; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 2 }
    Rectangle {
        y: box.bare ? 0 : 14
        width: parent.width; height: 21; radius: 4
        color: area.pressed || area.containsMouse ? Theme.controlHover : Theme.control
        Text {
            anchors.centerIn: parent
            readonly property real shown: area.pressed ? area.last : box.value   // while it is dragged, what it will be
            text: (box.signed && shown > 0 ? "+" : "") + shown.toFixed(box.decimals) + box.suffix
            color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5
        }
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            preventStealing: true
            Component.onCompleted: Pointers.use(this, "size-v")
            property real startY
            property real startV
            property real last
            function clamped(v) { return Math.max(box.from, Math.min(box.to, Math.round(v / box.step) * box.step)) }
            onPressed: (m) => { startY = m.y; startV = box.value; last = startV }
            onPositionChanged: (m) => {
                if (!pressed) return
                const v = clamped(startV + (startY - m.y) / 5 * box.step * (m.modifiers & Qt.ShiftModifier ? 0.2 : 1))
                if (v !== last) { last = v; box.edited(v, false) }
            }
            onReleased: if (last !== startV) box.edited(last, true)
            onDoubleClicked: { last = startV = box.defaultValue; box.edited(box.defaultValue, true) }
            onWheel: (w) => box.edited(clamped(box.value + (w.angleDelta.y > 0 ? 1 : -1) * box.step), true)
        }
    }
    Tip { text: box.label + "\n" + (box.tip ? box.tip + "\n" : "") + "Drag up or down, or turn the wheel. Double-click: back to normal"; on: area.containsMouse && !area.pressed }
}
