// Slim scroll bar of lists and pages
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.ScrollBar {
    id: bar
    implicitWidth: 10
    implicitHeight: 10
    padding: 2
    minimumSize: 0.08
    contentItem: Rectangle {
        radius: 3
        visible: bar.size < 1
        color: bar.pressed ? Theme.textDim : Qt.rgba(Theme.textDim.r, Theme.textDim.g, Theme.textDim.b, bar.hovered ? 0.7 : 0.45)
    }
    background: Item {}
}
