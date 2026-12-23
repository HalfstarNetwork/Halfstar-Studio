// The arrow at the end of a row that is wider than its place (toolbars, tabs)
import QtQuick
import Halfstar.Core

Rectangle {
    id: end
    property bool last: false
    property alias tip: arrow.tip
    signal clicked()
    anchors.right: last ? parent.right : undefined
    anchors.left: last ? undefined : parent.left
    width: 30
    height: parent.height
    color: Theme.panel
    Rectangle { x: end.last ? 0 : parent.width - 1; width: 1; height: parent.height; color: Theme.border }
    HIconButton {
        id: arrow
        anchors.centerIn: parent
        implicitWidth: 26
        iconName: end.last ? "right" : "left"
        iconSize: 14
        focusPolicy: Qt.NoFocus
        onClicked: end.clicked()
    }
}
