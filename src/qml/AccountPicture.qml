// The picture of the Halfstar account, its initial, or a silhouette when nobody signed in
import QtQuick
import Halfstar.Core

Item {
    id: pic
    property int size: 24
    implicitWidth: size
    implicitHeight: size

    Rectangle {
        anchors.fill: parent
        visible: Account.connected && image.status !== Image.Ready
        radius: width / 2
        color: Theme.accent
        Text {
            anchors.centerIn: parent
            text: Account.initial
            textFormat: Text.PlainText
            color: "#ffffff"
            font.family: Theme.fontFamily
            font.pixelSize: pic.size * 0.46
            font.weight: Font.DemiBold
        }
    }
    Image {
        id: image
        anchors.fill: parent
        source: Account.picture
        sourceSize: Qt.size(pic.size * 3, pic.size * 3)
        smooth: true
        mipmap: true
    }
    Icon { anchors.centerIn: parent; visible: !Account.connected; name: "person"; size: Math.round(pic.size * 0.7); color: Theme.text }
}
