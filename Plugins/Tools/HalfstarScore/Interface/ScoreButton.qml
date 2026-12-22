// A button with a sign of music
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core
import Halfstar.Score

T.AbstractButton {
    id: button
    property int sign
    property real signSize: 4.2
    property string tip
    implicitWidth: 28
    implicitHeight: 32
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    background: Rectangle { radius: 6; color: button.checked ? Theme.accentSoft : button.down ? Theme.controlHover : button.hovered ? Theme.hover : "transparent" }
    contentItem: MusicSign { code: button.sign; size: button.signSize; color: button.checked ? Theme.accent : Theme.text }
    Tip { text: button.tip; on: button.hovered && !button.down }
}
