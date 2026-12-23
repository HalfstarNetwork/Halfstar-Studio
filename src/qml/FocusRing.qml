// Around the control that the keyboard is on (Tab). Put it inside the control
import QtQuick
import Halfstar.Core

Rectangle {
    anchors.fill: parent
    anchors.margins: -1
    visible: parent && parent.visualFocus === true
    radius: Looks.glass ? height / 2 : 8
    color: "transparent"
    border.width: 2
    border.color: Theme.accent
}
