import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

Rectangle {
    implicitHeight: 24
    color: Theme.window
    Rectangle { width: parent.width; height: 1; color: Theme.border }
    Text {
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: Studio.status
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 0.5
        color: Theme.textDim
    }
    Text {
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        text: "CPU " + Studio.cpu + " %"
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 0.5
        color: Studio.cpu >= 80 ? "#ff453a" : Studio.cpu >= 55 ? "#ffb340" : Theme.textDim
        HoverHandler { id: cpuHover }
        T.ToolTip.visible: cpuHover.hovered
        T.ToolTip.delay: 500
        T.ToolTip.text: "Audio engine load. If it gets high, use a larger buffer in Settings › Audio."
    }
}
