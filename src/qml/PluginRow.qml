// An effect (or an installed plugin) in the Browser: one line to click, double-click or drag
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

Rectangle {
    id: row
    property var plugin
    property bool selected: false
    signal clicked()
    signal activated()
    signal starred()
    implicitHeight: 28
    radius: 4
    color: selected ? Theme.selection : hover.hovered ? Theme.hover : "transparent"
    HoverHandler { id: hover; cursorShape: area.drag.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor }

    Rectangle {
        id: badge
        x: 6
        anchors.verticalCenter: parent.verticalCenter
        width: 20; height: 20; radius: 4
        color: row.plugin.color
        Icon { anchors.centerIn: parent; name: row.plugin.icon; size: 14; color: "#ffffff" }
    }
    Text {
        id: label
        anchors.left: badge.right; anchors.leftMargin: 9
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(implicitWidth, row.width - x - 56)
        text: row.plugin.name
        elide: Text.ElideRight
        color: Theme.text
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }
    Text {
        anchors.left: label.right; anchors.leftMargin: 8
        anchors.right: buttons.left
        anchors.verticalCenter: parent.verticalCenter
        visible: !row.plugin.own
        text: row.plugin.detail
        elide: Text.ElideRight
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 1
    }
    Item {
        id: proxy
        Drag.active: area.drag.active
        Drag.dragType: Drag.Automatic
        Drag.supportedActions: Qt.CopyAction
        Drag.mimeData: { const m = {}; m[key] = row.plugin.item; return m }
        Drag.keys: [key]
        readonly property string key: row.plugin.instrument ? "application/x-halfstar-instrument" : "application/x-halfstar-effect"
        Drag.imageSource: grabbed
        Drag.hotSpot.x: 20
        Drag.hotSpot.y: 20
        property url grabbed
    }
    MouseArea {
        id: area
        anchors.fill: parent
        drag.target: proxy
        onPressed: row.grabToImage((r) => proxy.grabbed = r.url)   // what follows the pointer
        onClicked: row.clicked()
        onDoubleClicked: row.activated()
    }
    Row {
        id: buttons
        anchors.right: parent.right; anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        T.AbstractButton {
            width: 22; height: 22
            visible: row.plugin.favorite || hover.hovered
            contentItem: Item { Icon { anchors.centerIn: parent; name: "star"; size: 12; color: row.plugin.favorite ? "#e9a82c" : Theme.textDim } }
            onClicked: row.starred()
        }
        T.AbstractButton {
            id: addButton
            width: 22; height: 22
            visible: hover.hovered
            hoverEnabled: true
            contentItem: Item { Icon { anchors.centerIn: parent; name: "plus"; size: 12; color: addButton.hovered ? "#ffffff" : Theme.text } }
            background: Rectangle { radius: 4; color: addButton.hovered ? row.plugin.color : "transparent" }
            onClicked: row.activated()
            T.ToolTip.visible: hovered
            T.ToolTip.delay: 400
            T.ToolTip.text: row.plugin.instrument ? "New track with this instrument" : "Add to “" + Mixer.trackName + "”"
        }
    }
    T.ToolTip.visible: hover.hovered && !area.pressed && !addButton.hovered && row.plugin.description !== ""
    T.ToolTip.delay: 900
    T.ToolTip.text: row.plugin.description
}
