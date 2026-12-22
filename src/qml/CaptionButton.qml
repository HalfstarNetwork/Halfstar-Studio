import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.AbstractButton {
    id: control
    property string tip
    property string iconName
    property bool danger: false
    implicitWidth: 46
    implicitHeight: 46
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    contentItem: Item {
        Icon { anchors.centerIn: parent; name: control.iconName; size: 14; color: control.danger && control.hovered ? "#ffffff" : Theme.text }
    }
    background: Rectangle {
        color: control.danger && control.hovered ? "#c42b1c" : control.down ? Theme.controlHover : control.hovered ? Theme.hover : "transparent"
    }
    Accessible.name: control.tip
    Tip { text: control.tip; on: control.hovered && !control.down }
}
