import QtQuick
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
}
