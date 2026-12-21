// An instrument or an effect to click, double-click or drag onto a track
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

Rectangle {
    id: tile
    property var plugin
    property bool selected: false
    signal clicked()
    signal activated()
    signal starred()
    readonly property color tint: plugin.color
    implicitHeight: 62
    radius: 5
    color: area.pressed ? Qt.darker(face, Theme.dark ? 0.9 : 1.04) : hover.hovered ? Qt.lighter(face, Theme.dark ? 1.16 : 1.0) : face
    readonly property color face: Theme.dark ? Theme.control : "#ffffff"
    border.width: 1
    border.color: selected || hover.hovered ? tint : (Theme.dark ? Qt.rgba(0, 0, 0, 0.35) : Theme.border)

    HoverHandler { id: hover; cursorShape: area.drag.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor }

    // Icon on the colour of its family
    Rectangle {
        x: 7; y: 7
        width: 24; height: 24
        radius: 4
        color: tile.tint
        Icon { anchors.centerIn: parent; name: tile.plugin.icon; size: 16; color: "#ffffff" }
    }
    Text {
        x: 8
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 7
        width: parent.width - 14
        text: tile.plugin.name
        elide: Text.ElideRight
        color: Theme.text
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
        font.weight: Font.Medium
    }
    Text {
        x: 38
        y: 12
        width: parent.width - x - 26
        visible: !tile.plugin.own
        text: tile.plugin.detail
        elide: Text.ElideRight
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 2
    }

    Item {
        id: proxy
        Drag.active: area.drag.active
        Drag.dragType: Drag.Automatic
        Drag.supportedActions: Qt.CopyAction
        Drag.mimeData: { const m = {}; m[key] = tile.plugin.item; return m }
        Drag.keys: [key]
        readonly property string key: tile.plugin.instrument ? "application/x-halfstar-instrument" : "application/x-halfstar-effect"
        Drag.imageSource: grabbed
        Drag.hotSpot.x: 20
        Drag.hotSpot.y: 20
        property url grabbed
    }
    MouseArea {
        id: area
        anchors.fill: parent
        drag.target: proxy
        onPressed: tile.grabToImage((r) => proxy.grabbed = r.url)   // what follows the pointer
        onClicked: tile.clicked()
        onDoubleClicked: tile.activated()
    }
    // Favourite, and "add" for those who do not double-click
    Row {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 4
        T.AbstractButton {
            width: 20; height: 20
            visible: tile.plugin.favorite || hover.hovered
            contentItem: Item { Icon { anchors.centerIn: parent; name: "star"; size: 12; color: tile.plugin.favorite ? "#e9a82c" : Theme.textDim } }
            onClicked: tile.starred()
        }
        T.AbstractButton {
            id: addButton
            width: 20; height: 20
            visible: hover.hovered
            hoverEnabled: true
            contentItem: Item { Icon { anchors.centerIn: parent; name: "plus"; size: 12; color: addButton.hovered ? "#ffffff" : Theme.text } }
            background: Rectangle { radius: 4; color: addButton.hovered ? tile.tint : "transparent" }
            onClicked: tile.activated()
            T.ToolTip.visible: hovered
            T.ToolTip.delay: 400
            T.ToolTip.text: tile.plugin.instrument ? "New track with this instrument" : "Add to “" + Mixer.trackName + "”"
        }
    }
    T.ToolTip.visible: hover.hovered && !area.pressed && !addButton.hovered && tile.plugin.description !== ""
    T.ToolTip.delay: 900
    T.ToolTip.text: tile.plugin.description
}
