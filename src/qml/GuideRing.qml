// Where the guided tour is looking: a light around a button, that breathes. Put it inside the button
import QtQuick
import Halfstar.Core

Rectangle {
    property string name        // of the place, see Guide.target
    readonly property bool on: Guide.target === name
    visible: on
    anchors.fill: parent
    anchors.margins: 1
    radius: 8
    color: "transparent"
    border.width: 2
    border.color: Theme.accent
    SequentialAnimation on opacity {
        running: visible
        loops: Animation.Infinite
        NumberAnimation { from: 1; to: 0.25; duration: 700; easing.type: Easing.InOutSine }
        NumberAnimation { from: 0.25; to: 1; duration: 700; easing.type: Easing.InOutSine }
    }
}
