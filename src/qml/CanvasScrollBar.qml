// Scroll bar driving a painted editor (scrollX / scrollY of a CanvasItem)
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.ScrollBar {
    id: bar
    property var canvas
    readonly property bool horiz: orientation === Qt.Horizontal
    readonly property real viewSize: canvas ? (horiz ? canvas.width : canvas.height) : 1
    readonly property real total: canvas ? (horiz ? canvas.contentWidth : canvas.contentHeight) : 1
    readonly property real offset: canvas ? (horiz ? canvas.scrollX : canvas.scrollY) : 0
    policy: total > viewSize + 1 ? T.ScrollBar.AlwaysOn : T.ScrollBar.AlwaysOff
    visible: policy === T.ScrollBar.AlwaysOn
    size: total > 0 ? Math.min(1, viewSize / total) : 1
    position: total > 0 ? offset / total : 0
    onPositionChanged: if (pressed && canvas) {
        if (horiz) canvas.scrollX = position * total
        else canvas.scrollY = position * total
    }
    implicitWidth: 10
    implicitHeight: 10
    padding: 2
    contentItem: Rectangle {
        radius: 3
        color: bar.pressed ? Theme.textDim : Qt.rgba(Theme.textDim.r, Theme.textDim.g, Theme.textDim.b, bar.hovered ? 0.7 : 0.45)
    }
    background: Item {}
}
