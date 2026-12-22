import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.CheckBox {
    id: control
    property string tip
    font.family: Theme.fontFamily
    font.pointSize: Theme.fontSize
    spacing: 8
    indicator: Rectangle {
        implicitWidth: 16
        implicitHeight: 16
        x: control.leftPadding
        y: (control.height - height) / 2
        radius: 4
        color: control.checked ? Theme.accent : (Theme.dark ? Theme.control : "#ffffff")
        border.width: control.checked ? 0 : 1
        border.color: Theme.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.2)
        Text {
            anchors.centerIn: parent
            visible: control.checked
            text: "✓"
            color: "#ffffff"
            font.pixelSize: 12
            font.bold: true
        }
    }
    contentItem: Text {
        leftPadding: control.indicator.width + control.spacing
        text: control.text
        font: control.font
        color: Theme.text
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.WordWrap
    }
    Keys.onReturnPressed: { toggle(); toggled(); clicked() }
    FocusRing { anchors.margins: -3 }
    Tip { text: control.tip; on: control.hovered && !control.down }
}
