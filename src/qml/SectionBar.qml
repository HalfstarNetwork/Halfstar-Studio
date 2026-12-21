// Which bars are being edited: the same control, on the same section, in the Sequencer and the Piano roll
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

RowLayout {
    spacing: 2
    HIconButton { implicitWidth: 26; iconName: "left"; iconSize: 14; tip: "Previous bars\nMoves the section to the left"; onClicked: Section.step(-1) }
    Text {
        Layout.preferredWidth: 84
        horizontalAlignment: Text.AlignHCenter
        text: Section.text
        color: Theme.text
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
        font.weight: Font.DemiBold
    }
    HIconButton { implicitWidth: 26; iconName: "right"; iconSize: 14; tip: "Next bars\nMoves the section to the right"; onClicked: Section.step(1) }
    HComboBox {
        implicitWidth: 92
        readonly property var choices: [1, 2, 4, 8, 16]
        model: ["1 bar", "2 bars", "4 bars", "8 bars", "16 bars"]
        currentIndex: choices.indexOf(Section.bars)
        displayText: currentIndex >= 0 ? currentText : Section.bars + " bars"
        onActivated: (i) => Section.setBars(choices[i])
        tip: "Length of the section\nHow many bars you see and loop in the Sequencer and the Piano roll"
    }
}
