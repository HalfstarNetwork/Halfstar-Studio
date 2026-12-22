// Push button, macOS style: filled, rounded; "primary" takes the accent colour
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.Button {
    id: control
    property string tip
    property bool primary: false
    property string iconName: ""
    implicitHeight: 28
    implicitWidth: Math.max(64, contentItem.implicitWidth + leftPadding + rightPadding)
    leftPadding: iconName && !text ? 6 : 14
    rightPadding: iconName && !text ? 6 : 14
    font.family: Theme.fontFamily
    font.pointSize: Theme.fontSize
    hoverEnabled: true
    opacity: enabled || !primary ? 1 : 0.45        // what cannot be done yet does not call for a click
    focusPolicy: Qt.TabFocus

    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 6
            Icon {
                visible: control.iconName !== ""
                name: control.iconName
                color: control.primary ? "#ffffff" : (control.enabled ? Theme.text : Theme.textDim)
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                visible: control.text !== ""
                text: control.text
                font: control.font
                color: control.primary ? "#ffffff" : (control.enabled ? Theme.text : Theme.textDim)
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
    background: Rectangle {
        radius: Looks.glass ? height / 2 : 7
        GlassSheen { visible: Looks.glass && !control.flat }
        ReliefSheen { visible: Looks.relief && !control.flat; pressed: control.down || control.checked }
        color: control.primary ? (control.down ? Qt.darker(Theme.accent, 1.12) : control.hovered ? Qt.lighter(Theme.accent, 1.08) : Theme.accent)
             : control.flat ? (control.down ? Theme.controlHover : control.hovered ? Theme.hover : "transparent")
             : control.checked ? Theme.accentSoft
             : (control.down ? Qt.darker(Theme.controlHover, Theme.dark ? 0.9 : 1.05) : control.hovered ? Theme.controlHover : Theme.control)
        // a soft edge under light-mode buttons, like AppKit
        border.width: !control.primary && !control.flat && !Theme.dark ? 1 : 0
        border.color: Qt.rgba(0, 0, 0, 0.06)
    }
    Accessible.name: control.text || control.tip.split("\n")[0]
    Accessible.description: control.tip.split("\n").slice(1).join(" ")
    Keys.onReturnPressed: control.press()
    Keys.onEnterPressed: control.press()
    // As a click would. Space plays the song
    function press() { if (!enabled) return; if (checkable) { toggle(); toggled() } clicked() }
    FocusRing {}
    Tip { text: control.tip; on: control.hovered && !control.down }
}
