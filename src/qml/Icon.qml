// In-house vector icon in a given colour: Icon { name: "play"; color: Theme.text }
import QtQuick
import Halfstar.Core

Image {
    property string name
    property color color: Theme.text
    property int size: 16
    width: size
    height: size
    property bool fine: false       // thin lines, in every style
    // Machines need a little more room than signs
    scale: Looks.relief && !fine && /^(play|stop|record|headphones|mic|mute|solo|mixer|piano|grid|song|wave|plugin|midi|macro|tune|tape|capture|vinyl)$/.test(name) ? 1.15 : 1
    sourceSize: Qt.size(size * 2 * scale, size * 2 * scale)
    source: name ? "image://icons/" + name + "/" + String(color).slice(1) + (fine ? "/fine" : Looks.relief ? "/relief" : "") : ""
    smooth: true
    fillMode: Image.PreserveAspectFit
}
