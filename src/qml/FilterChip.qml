// Small filter button: one of a row of choices
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.AbstractButton {
    id: chip
    property string tip
    property color tint: Theme.accent
    property string iconName: ""
    property int count: -1
    checkable: false
    implicitHeight: 24
    implicitWidth: row.implicitWidth + 16
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 5
            Icon { visible: chip.iconName !== ""; anchors.verticalCenter: parent.verticalCenter; name: chip.iconName; fine: true; size: 14; color: chip.checked ? "#ffffff" : chip.tint }
            Text {
                visible: text !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: chip.text
                color: chip.checked ? "#ffffff" : Theme.text
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize - 1
                font.weight: chip.checked ? Font.DemiBold : Font.Medium
            }
            Text {
                visible: chip.count >= 0
                anchors.verticalCenter: parent.verticalCenter
                text: chip.count
                color: chip.checked ? Qt.rgba(1, 1, 1, 0.75) : Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize - 2
            }
        }
    }
    background: Rectangle {
        radius: 4
        color: chip.checked ? chip.tint : chip.down ? Theme.controlHover : chip.hovered ? Theme.controlHover : Theme.control
    }
    Accessible.name: chip.text || chip.tip.split("\n")[0]
    Accessible.description: chip.tip.split("\n").slice(1).join(" ")
    Keys.onReturnPressed: chip.press()
    Keys.onEnterPressed: chip.press()
    // As a click would. Space plays the song
    function press() { if (!enabled) return; if (checkable) { toggle(); toggled() } clicked() }
    FocusRing {}
    Tip { text: chip.tip; on: chip.hovered && !chip.down }
}
