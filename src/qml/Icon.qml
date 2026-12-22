// In-house vector icon in a given colour: Icon { name: "play"; color: Theme.text }
import QtQuick
import Halfstar.Core

Image {
    property string name
    property color color: Theme.text
    property int size: 16
    width: size
    height: size
    // Objects need a little more room than signs
    scale: Looks.relief && !/^(win-|left|right|up|down|plus|minus|zoom|fit|follow)/.test(name) ? 1.2 : 1
    sourceSize: Qt.size(size * 2 * scale, size * 2 * scale)
    source: name ? "image://icons/" + name + "/" + String(color).slice(1) + (Looks.relief ? "/relief" : "") : ""
    smooth: true
    fillMode: Image.PreserveAspectFit
}
