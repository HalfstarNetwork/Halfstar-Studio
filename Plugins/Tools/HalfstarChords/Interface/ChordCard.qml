// A chord of the section: its name, its degree in the key
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.AbstractButton {
    id: card
    property var chord
    property bool selected: false
    property bool playing: false
    signal menuRequested()
    readonly property bool filled: chord.name !== ""
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    background: Rectangle {
        radius: 9
        color: card.playing ? Theme.accentSoft : card.hovered ? Theme.hover : card.filled ? Theme.control : "transparent"
        border.width: card.selected ? 2 : 1
        border.color: card.selected ? Theme.accent : card.filled ? "transparent" : Theme.borderStrong
    }
    contentItem: Item {
        Text { x: 9; y: 5; text: card.chord.bar + 1; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 2 }
        Column {
            anchors.centerIn: parent
            width: parent.width - 8
            spacing: 1
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: card.filled ? card.chord.name : card.chord.other ? "Notes" : "+"
                color: card.filled ? Theme.text : Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize + (card.filled ? 9 : 4)
                fontSizeMode: Text.HorizontalFit
                minimumPointSize: 8
                font.weight: card.filled ? Font.DemiBold : Font.Normal
            }
            Text {
                visible: card.filled
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: card.chord.degree
                color: card.chord.inKey ? Theme.textDim : "#e08a2c"
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize
            }
        }
    }
    Tip {
        on: card.hovered && !card.down
        text: card.filled ? card.chord.name + "\nClick to hear it and to change it. Right-click: split the bar, clear"
            : card.chord.other ? "Notes\nThey make no chord that has a name. Choose one below to replace them" : "No chord yet\nChoose one below"
    }
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: card.menuRequested() }
}
