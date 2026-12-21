// Slider, macOS style: accent track and a white pill knob
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.Slider {
    id: control
    implicitHeight: 22
    implicitWidth: 160
    background: Rectangle {
        x: control.leftPadding
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: control.availableWidth
        height: 5
        radius: 2.5
        color: Theme.dark ? Qt.lighter(Theme.control, 1.1) : "#dcdde1"
        Rectangle { width: control.visualPosition * parent.width; height: parent.height; radius: 2.5; color: Theme.accent }
    }
    handle: Rectangle {
        x: control.leftPadding + control.visualPosition * (control.availableWidth - width)
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: 22
        height: 15
        radius: 7.5
        color: "#ffffff"
        border.width: 1
        border.color: Theme.dark ? "#2a2b2f" : "#c8cacf"
    }
}
