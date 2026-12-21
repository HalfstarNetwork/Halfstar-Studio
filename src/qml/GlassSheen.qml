// Light on a control made of glass: brighter at the top, a thin bright edge. Fills its parent
import QtQuick
import Halfstar.Core

Rectangle {
    visible: Looks.glass
    anchors.fill: parent
    radius: parent.radius
    border.width: 1
    border.color: Theme.dark ? Qt.rgba(1, 1, 1, 0.13) : Qt.rgba(0.1, 0.15, 0.3, 0.1)
    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, Theme.dark ? 0.11 : 0.55) }
        GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, Theme.dark ? 0.03 : 0.12) }
        GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0) }
    }
}
