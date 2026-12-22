// A tab of the workspace: icon, title, close button; accent underline when active
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.AbstractButton {
    id: tab
    property string tip
    property string title
    property string iconName
    property bool active
    property string place       // for the guided tour
    signal closeClicked()
    implicitHeight: 38
    implicitWidth: row.implicitWidth + 22
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    contentItem: Item {
        Row {
            id: row
            anchors.verticalCenter: parent.verticalCenter
            x: 11
            spacing: 7
            Icon { anchors.verticalCenter: parent.verticalCenter; name: tab.iconName; size: 14; color: tab.active ? Theme.text : Theme.textDim }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: tab.title
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize
                font.weight: tab.active ? Font.Medium : Font.Normal
                color: tab.active ? Theme.text : Theme.textDim
            }
            T.AbstractButton {
                id: close
                anchors.verticalCenter: parent.verticalCenter
                width: 18; height: 18
                hoverEnabled: true
                opacity: tab.hovered || tab.active ? 1 : 0
                contentItem: Item { Icon { anchors.centerIn: parent; name: "win-close"; size: 9; color: Theme.textDim } }
                background: Rectangle { radius: 4; color: close.hovered ? Theme.controlHover : "transparent" }
                onClicked: tab.closeClicked()
            }
        }
    }
    background: Item {
        Rectangle { anchors.fill: parent; anchors.topMargin: 4; anchors.bottomMargin: 4; radius: 7; color: tab.active ? Theme.panel : tab.hovered ? Theme.hover : "transparent" }
        Rectangle { visible: tab.active; anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter; width: parent.width - 16; height: 2; radius: 1; color: Theme.accent }
    }
    MiddleClose { onClosed: tab.closeClicked() }
    GuideRing { name: tab.place; visible: on && tab.place !== "" && !tab.active; anchors.topMargin: 4; anchors.bottomMargin: 4 }
    Accessible.name: tab.title
    Accessible.description: tab.tip.split("\n").slice(1).join(" ")
    Keys.onReturnPressed: tab.press()
    Keys.onEnterPressed: tab.press()
    // As a click would. Space plays the song
    function press() { if (!enabled) return; if (checkable) { toggle(); toggled() } clicked() }
    FocusRing {}
    Tip { text: tab.tip; on: tab.hovered && !tab.down }
}
