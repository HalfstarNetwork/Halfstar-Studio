// The takes of the selected recording, over the clip bar
import QtQuick
import Halfstar.Core

Rectangle {
    id: panel
    color: Theme.panel
    implicitHeight: Math.min(takes.implicitHeight, 5 * 34 + 24) + 9
    Rectangle { width: parent.width; height: 1; color: Theme.border }
    HFlickable {
        anchors.fill: parent
        anchors.topMargin: 5
        anchors.bottomMargin: 4
        contentHeight: takes.implicitHeight
        TakesView { id: takes; width: parent.width; height: implicitHeight }
    }
}
