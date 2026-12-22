import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.TextField {
    id: control
    property string tip
    implicitHeight: 28
    implicitWidth: 200
    leftPadding: 10
    rightPadding: 10
    font.family: Theme.fontFamily
    font.pointSize: Theme.fontSize
    color: Theme.text
    placeholderTextColor: Theme.textDim
    selectionColor: Theme.accent
    selectedTextColor: "#ffffff"
    verticalAlignment: TextInput.AlignVCenter
    background: Rectangle {
        radius: Looks.glass ? height / 2 : 7
        color: Theme.field
        border.width: control.activeFocus ? 2 : 1
        border.color: control.activeFocus ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.7)
                                          : (Theme.dark ? Qt.rgba(1, 1, 1, 0.1) : Qt.rgba(0, 0, 0, 0.14))
    }
    Accessible.name: control.tip.split("\n")[0] || control.placeholderText
    Accessible.description: control.tip.split("\n").slice(1).join(" ")
    Tip { text: control.tip; on: control.hovered && !control.activeFocus }
}
