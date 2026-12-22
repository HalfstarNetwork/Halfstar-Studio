// The sign of an instrument or an effect: thin lines, in the colour of its family
import QtQuick
import Halfstar.Core

Icon {
    property color tint: Theme.text
    fine: true
    size: 18
    color: Theme.dark ? Qt.lighter(tint, 1.18) : Qt.darker(tint, 1.12)
}
