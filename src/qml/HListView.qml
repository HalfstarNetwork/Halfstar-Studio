// List: wheel, trackpad and scroll bar. Dragging the rows does not scroll.
import QtQuick
import QtQuick.Controls.Basic as T

ListView {
    id: view
    property bool showsScrollBar: true      // it scrolls without one too
    interactive: false
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    T.ScrollBar.vertical: HScrollBar { visible: view.showsScrollBar }
    WheelScroll { view: view }
}
