import QtQuick
import Halfstar.Core

Rectangle {
    property string title
    color: Theme.panel
    Column {
        anchors.centerIn: parent
        spacing: 6
        Text { anchors.horizontalCenter: parent.horizontalCenter; text: title; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 4; font.weight: Font.DemiBold; color: Theme.text }
        Text { anchors.horizontalCenter: parent.horizontalCenter; text: "Being moved to Qt Quick"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; color: Theme.textDim }
    }
}
