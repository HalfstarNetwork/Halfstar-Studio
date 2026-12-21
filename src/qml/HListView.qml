// List: wheel, trackpad and scroll bar. Dragging the rows does not scroll.
import QtQuick
import QtQuick.Controls.Basic as T

ListView {
    id: view
    interactive: false
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    T.ScrollBar.vertical: HScrollBar {}
    WheelScroll { view: view }
}
