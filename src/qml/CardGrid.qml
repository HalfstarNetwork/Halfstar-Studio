// Cards side by side, as many as fit, filling the width; the arrows go from one to the next
import QtQuick
import QtQuick.Controls.Basic as T

GridView {
    id: grid
    property real wanted: 230           // width of a card, at least
    property real gap: 12
    readonly property int columns: Math.max(1, Math.floor(width / (wanted + gap)))
    cellWidth: Math.floor(width / columns)     // the scroll bar fits in the last gap
    cellHeight: Math.round((cellWidth - gap) * 0.42) + 58 + gap
    interactive: false
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    keyNavigationEnabled: true
    currentIndex: -1
    T.ScrollBar.vertical: HScrollBar {}
    WheelScroll { view: grid }
}
