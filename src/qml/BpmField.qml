// Tempo: drag up/down or type a value
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

Rectangle {
    id: field
    implicitWidth: 96
    implicitHeight: 30
    radius: Looks.glass ? height / 2 : 7
    color: Theme.field
    border.width: input.activeFocus ? 2 : 1
    border.color: input.activeFocus ? Theme.accent : (Theme.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.12))
    TextInput {
        id: input
        anchors.fill: parent
        anchors.rightMargin: 34
        horizontalAlignment: TextInput.AlignRight
        verticalAlignment: TextInput.AlignVCenter
        text: Studio.bpm.toFixed(1)
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
        font.weight: Font.Medium
        color: Theme.text
        selectByMouse: true
        activeFocusOnTab: true
        Connections { target: Studio; function onDialogRequested(name) { if (name === "tempo") { input.forceActiveFocus(); input.selectAll() } } }
        Accessible.name: "Tempo"
        validator: DoubleValidator { bottom: 40; top: 300; decimals: 2 }
        onEditingFinished: { Studio.setBpm(parseFloat(text)); Studio.commitBpm(); focus = false }
    }
    Text {
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        text: "BPM"
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 1
        color: Theme.textDim
    }
    HoverHandler { id: over }
    Tip { text: "Tempo\nDrag up or down, turn the wheel, or click to type it"; on: over.hovered && !input.activeFocus }
    MouseArea {
        // drag the value; click to type
        anchors.fill: parent
        enabled: !input.activeFocus
        Component.onCompleted: Pointers.use(this, "size-v")
        property real startY
        property real startBpm
        property bool moved
        onPressed: (m) => { startY = m.y; startBpm = Studio.bpm; moved = false }
        onPositionChanged: (m) => {
            const d = (startY - m.y) / ((m.modifiers & Qt.ShiftModifier) ? 20 : 4)
            if (Math.abs(d) >= 0.5) moved = true
            if (moved) Studio.setBpm(Math.round((startBpm + d) * 10) / 10)
        }
        onReleased: { if (moved) Studio.commitBpm(); else { input.forceActiveFocus(); input.selectAll() } }
        onWheel: (w) => { Studio.setBpm(Studio.bpm + (w.angleDelta.y > 0 ? 1 : -1)); Studio.commitBpm() }
    }
}
