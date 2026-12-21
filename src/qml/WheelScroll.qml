// Scrolls a Flickable with the mouse wheel or the trackpad. Used by HFlickable and
// HListView, which never scroll by dragging their content (as on a phone).
import QtQuick

WheelHandler {
    id: wheel
    property Flickable view
    property real notch: 64                 // pixels per wheel notch
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    orientation: Qt.Vertical
    target: null

    function clampX(x) { return Math.max(view.originX, Math.min(x, view.originX + Math.max(0, view.contentWidth - view.width))) }
    function clampY(y) { return Math.max(view.originY, Math.min(y, view.originY + Math.max(0, view.contentHeight - view.height))) }

    onWheel: (e) => {
        const horizontal = view.contentWidth > view.width + 1 && view.contentHeight <= view.height + 1
        const pixels = e.pixelDelta.y !== 0 || e.pixelDelta.x !== 0
        const d = pixels ? (horizontal && Math.abs(e.pixelDelta.x) > Math.abs(e.pixelDelta.y) ? e.pixelDelta.x : e.pixelDelta.y)
                         : (horizontal && e.angleDelta.x !== 0 ? e.angleDelta.x : e.angleDelta.y) / 120 * notch
        const from = horizontal ? view.contentX : view.contentY
        const to = horizontal ? clampX(from - d) : clampY(from - d)
        if (to !== from) { if (horizontal) view.contentX = to; else view.contentY = to }
        e.accepted = to !== from             // at the end of the list, let the area around scroll
    }
}
