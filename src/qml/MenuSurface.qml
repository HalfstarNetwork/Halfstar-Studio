// Background of floating surfaces (menus, pop-up lists): rounded, hairline, soft shadow
import QtQuick
import Halfstar.Core

Item {
    id: surface
    readonly property real corner: Looks.glass ? 16 : 10
    // shadow drawn as a few expanding translucent rectangles (no effects module needed)
    Repeater {
        model: 6
        Rectangle {
            anchors.fill: parent
            anchors.margins: -(index + 1)
            anchors.topMargin: -(index + 1) + 3
            radius: surface.corner + index
            color: "transparent"
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, (Theme.dark ? 0.16 : 0.05) * (1 - index / 6))
        }
    }
    // Inside the round corners: it is square
    Loader { anchors.fill: parent; anchors.margins: 5; active: Looks.glass; sourceComponent: GlassBlur {} }
    Rectangle {
        anchors.fill: parent
        radius: surface.corner
        color: Looks.glass ? Qt.rgba(Theme.menu.r, Theme.menu.g, Theme.menu.b, Theme.dark ? 0.88 : 0.86) : Theme.menu
        GlassSheen { visible: Looks.glass; gradient: null; color: "transparent" }
        border.width: 1
        border.color: Theme.dark ? Qt.rgba(1, 1, 1, 0.1) : Qt.rgba(0, 0, 0, 0.1)
    }
}
