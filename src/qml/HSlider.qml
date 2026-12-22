// Slider: macOS style (accent track, white pill) or, with an analog style,
// a recessed groove and a ridged console cap
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.Slider {
    id: control
    property string tip
    readonly property bool analog: Looks.slider === "analog"
    implicitHeight: analog ? 26 : 22
    implicitWidth: 160
    background: Item {
        x: control.leftPadding
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: control.availableWidth
        height: control.analog ? 6 : 5
        Rectangle {
            visible: !control.analog
            anchors.fill: parent
            radius: 2.5
            color: Theme.dark ? Qt.lighter(Theme.control, 1.1) : "#dcdde1"
            Rectangle { width: control.visualPosition * parent.width; height: parent.height; radius: 2.5; color: Theme.accent }
        }
        Rectangle {
            visible: control.analog
            anchors.fill: parent
            radius: 3
            border.width: 1
            border.color: Theme.dark ? Qt.rgba(1, 1, 1, 0.07) : Qt.rgba(1, 1, 1, 0.7)
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#000000" }
                GradientStop { position: 0.6; color: "#18181b" }
                GradientStop { position: 1.0; color: "#303135" }
            }
            Rectangle {   // thin LED line for the value
                x: 2; y: parent.height / 2 - 1
                width: Math.max(0, control.visualPosition * (parent.width - 4)); height: 2
                radius: 1
                color: Theme.accent
                opacity: 0.9
            }
        }
    }
    handle: Item {
        x: control.leftPadding + control.visualPosition * (control.availableWidth - width)
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: control.analog ? 16 : 22
        height: control.analog ? 24 : 15
        Rectangle {
            visible: !control.analog
            anchors.fill: parent
            radius: 7.5
            color: "#ffffff"
            border.width: 1
            border.color: Theme.dark ? "#2a2b2f" : "#c8cacf"
        }
        // console cap: drop shadow, ridged body, white centre line
        Rectangle { visible: control.analog; x: -1; y: 2; width: parent.width + 2; height: parent.height; radius: 3; color: Qt.rgba(0, 0, 0, 0.35) }
        Rectangle {
            visible: control.analog
            anchors.fill: parent
            radius: 2.5
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, 0.7)
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "#d4d6da" }
                GradientStop { position: 0.42; color: "#979aa0" }
                GradientStop { position: 0.5; color: "#5e6066" }
                GradientStop { position: 0.58; color: "#979aa0" }
                GradientStop { position: 1.0; color: "#55575c" }
            }
            Row {
                anchors.centerIn: parent
                spacing: 2
                Repeater { model: 4; Rectangle { width: 1; height: 14; color: Qt.rgba(0, 0, 0, index === 1 || index === 2 ? 0 : 0.35) } }
            }
            Rectangle { anchors.centerIn: parent; width: 2; height: parent.height - 4; color: "#f6f6f4" }
        }
    }
    Accessible.name: control.tip.split("\n")[0]
    Accessible.description: control.tip.split("\n").slice(1).join(" ")
    FocusRing {}
    Tip { text: control.tip; on: control.hovered && !control.pressed }
}
