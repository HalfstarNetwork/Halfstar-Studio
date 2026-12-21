// Background of floating surfaces (menus, pop-up lists): rounded, hairline, soft shadow
import QtQuick
import Halfstar.Core

Item {
    // shadow drawn as a few expanding translucent rectangles (no effects module needed)
    Repeater {
        model: 6
        Rectangle {
            anchors.fill: parent
            anchors.margins: -(index + 1)
            anchors.topMargin: -(index + 1) + 3
            radius: 10 + index
            color: "transparent"
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, (Theme.dark ? 0.16 : 0.05) * (1 - index / 6))
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: 10
        color: Theme.menu
        border.width: 1
        border.color: Theme.dark ? Qt.rgba(1, 1, 1, 0.1) : Qt.rgba(0, 0, 0, 0.1)
    }
}
