// Draws the hint of what is under the mouse: below it, or above when there is no room
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.ToolTip {
    id: layer
    readonly property real room: parent ? parent.width : 0
    readonly property real below: Hints.place.y + Hints.place.height + 7
    visible: Hints.shown
    enabled: false          // never takes the mouse
    delay: -1
    timeout: -1
    padding: 0
    margins: 0
    z: 1000000
    width: col.width + 22
    height: col.height + 15
    x: Math.round(Math.max(6, Math.min(room - width - 6, Hints.place.x + Hints.place.width / 2 - width / 2)))
    y: Math.round(parent && below + height > parent.height - 4 ? Hints.place.y - height - 7 : below)
    background: MenuSurface {}
    contentItem: Item {
        TextMetrics { id: nameSize; font: name.font; text: Hints.title }
        TextMetrics { id: whatSize; font: what.font; text: Hints.body.split("\n").reduce((a, b) => b.length > a.length ? b : a, "") }
        Column {
            id: col
            x: 11; y: 7
            spacing: 2
            width: Math.min(300, Math.ceil(Math.max(nameSize.width, whatSize.width)) + 1)
            Text { id: name; width: parent.width; wrapMode: Text.WordWrap; text: Hints.title; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: what.visible ? Font.DemiBold : Font.Normal }
            Text { id: what; width: parent.width; visible: text !== ""; wrapMode: Text.WordWrap; text: Hints.body; textFormat: Text.PlainText; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5 }
        }
    }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 80 } }
    exit: null
}
