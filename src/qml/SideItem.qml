import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

T.AbstractButton {
    id: item
    property string tip
    property string iconName
    property bool active
    Layout.fillWidth: true
    implicitHeight: 32
    hoverEnabled: true
    contentItem: Row {
        spacing: 9
        leftPadding: 10
        Icon { anchors.verticalCenter: parent.verticalCenter; name: item.iconName; size: 14; color: item.active ? Theme.text : Theme.textDim }
        Text { anchors.verticalCenter: parent.verticalCenter; text: item.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: item.active ? Font.Medium : Font.Normal; color: Theme.text }
    }
    background: Rectangle { radius: 7; color: item.active ? Theme.selection : item.hovered ? Theme.hover : "transparent" }
    Accessible.name: item.text
    Accessible.description: item.tip.split("\n").slice(1).join(" ")
    Keys.onReturnPressed: item.press()
    Keys.onEnterPressed: item.press()
    // As a click would. Space plays the song
    function press() { if (!enabled) return; if (checkable) { toggle(); toggled() } clicked() }
    FocusRing {}
    Tip { text: item.tip; on: item.hovered && !item.down }
}
