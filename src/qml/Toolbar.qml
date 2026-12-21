// Editor toolbar strip: a row of controls above a canvas
import QtQuick
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    default property alias content: row.data
    implicitHeight: 44
    color: Theme.panel
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
    RowLayout {
        id: row
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 6
    }
}
