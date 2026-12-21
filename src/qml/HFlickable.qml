// Scroll area: wheel, trackpad and scroll bar. Dragging the content does not scroll.
import QtQuick

Flickable {
    id: view
    interactive: false
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    WheelScroll { view: view }
    WheelScroll { view: view; orientation: Qt.Horizontal }
}
