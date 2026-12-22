import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.AbstractButton {
    id: b
    property color onColor: Theme.accent
    property color onTextColor: "#ffffff"
    property string tip
    checkable: true
    implicitHeight: 20
    implicitWidth: 24
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    contentItem: Text {
        text: b.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 1
        font.weight: Font.DemiBold
        color: b.checked ? b.onTextColor : b.hovered ? Theme.text : Theme.textDim
    }
    background: Rectangle { radius: 4; color: b.checked ? b.onColor : b.hovered ? Theme.controlHover : Theme.control; ReliefSheen { pressed: b.checked } }
    Accessible.name: b.tip.split("\n")[0] || b.text
    Accessible.description: b.tip.split("\n").slice(1).join(" ")
    Keys.onReturnPressed: b.press()
    Keys.onEnterPressed: b.press()
    // As a click would. Space plays the song
    function press() { if (!enabled) return; if (checkable) { toggle(); toggled() } clicked() }
    FocusRing {}
    Tip { text: b.tip; on: b.hovered && !b.down }
}
