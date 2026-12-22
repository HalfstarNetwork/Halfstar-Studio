// A card of the welcome screen: the picture of a song, its name and a line about it
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.AbstractButton {
    id: card
    property string source              // see SongPicture
    property string title
    property string detail
    property string note                // on the right: a date...
    property string badge               // over the picture
    property string iconName: "plus"    // when there is nothing to draw
    property bool chosen: false
    property bool lifted: hovered || chosen || activeFocus
    default property alias extra: corner.data
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    leftPadding: 0; rightPadding: 0; topPadding: 0; bottomPadding: 0
    Accessible.name: card.title
    Accessible.description: [card.detail, card.badge, card.note].filter(t => t).join(", ")
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    background: Rectangle {
        radius: 10
        color: card.lifted ? Theme.hover : Theme.dark ? Qt.lighter(Theme.panel, 1.08) : "#ffffff"
        border.width: card.chosen || card.activeFocus ? 2 : 1
        border.color: card.chosen || card.activeFocus ? Theme.accent : Theme.border
    }
    contentItem: Item {
        Rectangle {
            id: screen
            x: 6; y: 6
            width: parent.width - 12
            height: parent.height - 58
            radius: 6
            color: Theme.field
            SongPicture { id: picture; anchors.fill: parent; anchors.margins: 8; source: card.source }
            Icon { anchors.centerIn: parent; visible: picture.empty; name: card.iconName; size: 18; color: Theme.textDim }
            Rectangle {
                visible: card.badge !== ""
                x: 6; y: 6
                width: badgeText.implicitWidth + 12; height: 18; radius: 5
                color: "#e5a72b"
                Text { id: badgeText; anchors.centerIn: parent; text: card.badge; color: "#241a00"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1.5; font.weight: Font.DemiBold }
            }
            // Hears a template
            HIconButton {
                id: listen
                readonly property string template: card.source.startsWith("template:") ? card.source.slice(9) : ""
                readonly property bool current: template !== "" && Listen.current === template
                visible: template !== "" && (card.hovered || current)
                anchors { right: parent.right; bottom: parent.bottom; margins: 4 }
                filled: true
                iconName: current ? "stop" : "play"
                iconSize: 14
                tip: current ? "Stop" : "Listen\nThe first bars of this template"
                onClicked: Listen.toggle(template)
                opacity: current && Listen.preparing ? 0.5 : 1
            }
            Item { id: corner; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 4; width: childrenRect.width; height: childrenRect.height }
        }
        Text {
            id: name
            anchors.top: screen.bottom
            anchors.topMargin: 7
            x: 12
            width: parent.width - 24
            text: card.title
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: Theme.text
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize + 0.5
            font.weight: Font.DemiBold
        }
        Text {
            anchors.top: name.bottom
            anchors.topMargin: 2
            x: 12
            width: parent.width - 24 - (noteText.visible ? noteText.implicitWidth + 8 : 0)
            text: card.detail
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize - 0.5
        }
        Text {
            id: noteText
            visible: text !== ""
            anchors.top: name.bottom
            anchors.topMargin: 2
            anchors.right: parent.right
            anchors.rightMargin: 12
            text: card.note
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize - 0.5
        }
    }
}
