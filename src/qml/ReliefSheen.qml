// A button of a machine: rounded, lit from above, that goes down when it is pressed. Fills its parent
import QtQuick
import Halfstar.Core

Rectangle {
    property bool pressed: false
    visible: Looks.relief
    anchors.fill: parent
    radius: parent.radius
    border.width: 1
    border.color: Theme.dark ? Qt.rgba(0, 0, 0, 0.55) : Qt.rgba(0, 0, 0, 0.22)
    gradient: Gradient {
        GradientStop { position: 0.0; color: pressed ? Qt.rgba(0, 0, 0, 0.35) : Qt.rgba(1, 1, 1, Theme.dark ? 0.17 : 0.8) }
        GradientStop { position: 0.12; color: pressed ? Qt.rgba(0, 0, 0, 0.2) : Qt.rgba(1, 1, 1, Theme.dark ? 0.1 : 0.45) }
        GradientStop { position: 0.55; color: Qt.rgba(1, 1, 1, 0) }
        GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, pressed ? 0.04 : Theme.dark ? 0.28 : 0.13) }
    }
}
