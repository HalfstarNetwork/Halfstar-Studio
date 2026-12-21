// Borderless icon button (toolbars, title bar); checkable buttons tint with the accent
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.AbstractButton {
    id: control
    property string iconName
    property int iconSize: 16
    property bool filled: false        // transport style: filled square
    property string tip: ""
    implicitWidth: 32
    implicitHeight: 30
    hoverEnabled: true
    focusPolicy: Qt.NoFocus

    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            name: control.iconName
            size: control.iconSize
            color: control.checked ? Theme.accent : (control.enabled ? Theme.text : Theme.textDim)
        }
    }
    background: Rectangle {
        radius: Looks.glass ? height / 2 : 7
        GlassSheen { visible: Looks.glass && (control.filled || control.checked) }
        color: control.checked ? Theme.accentSoft
             : control.down ? Theme.controlHover
             : control.hovered ? (control.filled ? Theme.controlHover : Theme.hover)
             : control.filled ? Theme.control : "transparent"
    }
    Tip { text: control.tip; on: control.hovered && !control.down }
}
