// A chord to choose. The dots say how well it comes after the one before
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.AbstractButton {
    id: pad
    property var chord
    property int number: 0
    signal heard()
    implicitWidth: 112
    implicitHeight: 64
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    background: Rectangle {
        radius: 9
        color: pad.chord.current ? Theme.accentSoft : pad.down ? Qt.darker(Theme.controlHover, 1.08) : pad.hovered ? Theme.controlHover : Theme.control
        border.width: pad.chord.follows === 3 ? 1.5 : 0
        border.color: Theme.accent
    }
    contentItem: Item {
        Text { x: 8; y: 4; visible: pad.number > 0; text: pad.number; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 2 }
        Column {
            anchors.centerIn: parent
            width: parent.width
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: pad.chord.name; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 5; font.weight: Font.DemiBold; fontSizeMode: Text.HorizontalFit; minimumPointSize: 8 }
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: pad.chord.degree; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
        }
        Row {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: 7
            anchors.rightMargin: 8
            spacing: 3
            Repeater { model: pad.chord.follows; Rectangle { width: 5; height: 5; radius: 2.5; color: Theme.accent } }
        }
    }
    Tip {
        on: pad.hovered && !pad.down
        text: pad.chord.name + "\n" + (pad.chord.follows === 3 ? "Comes naturally after the chord before. " : pad.chord.follows > 0 ? "Follows the chord before. " : "") + "Click to write it, right-click only to hear it"
    }
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: pad.heard() }
}
