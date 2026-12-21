// In-house vector icon in a given colour: Icon { name: "play"; color: Theme.text }
import QtQuick
import Halfstar.Core

Image {
    property string name
    property color color: Theme.text
    property int size: 16
    width: size
    height: size
    sourceSize: Qt.size(size * 2, size * 2)
    source: name ? "image://icons/" + name + "/" + String(color).slice(1) : ""
    smooth: true
    fillMode: Image.PreserveAspectFit
}
