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
    focusPolicy: Qt.NoFocus
    contentItem: Text {
        text: b.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 1
        font.weight: Font.DemiBold
        color: b.checked ? b.onTextColor : b.hovered ? Theme.text : Theme.textDim
    }
    background: Rectangle { radius: 4; color: b.checked ? b.onColor : b.hovered ? Theme.controlHover : Theme.control }
    T.ToolTip.visible: tip !== "" && hovered
    T.ToolTip.delay: 600
    T.ToolTip.text: tip
}
