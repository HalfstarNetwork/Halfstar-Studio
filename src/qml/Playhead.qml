// Playhead over a painted editor
import QtQuick
import Halfstar.Core

Item {
    id: head
    property var canvas
    property int from: 0                      // where the flag sits
    property color color: Theme.text
    visible: canvas && canvas.playheadX >= 0
    x: canvas ? Math.round(canvas.playheadX * Screen.devicePixelRatio) / Screen.devicePixelRatio : 0
    y: from
    height: parent ? parent.height - from : 0
    Rectangle { width: 1; height: parent.height; color: head.color }
    Rectangle { x: -4; width: 9; height: 6; radius: 1.5; color: head.color }
    Rectangle { x: -2; y: 3; width: 5; height: 5; rotation: 45; color: head.color }
}
