// Editor toolbar strip: a row of controls above a canvas. In a narrow window it scrolls: with the wheel,
// with the arrows at its ends, and by itself to the control that the keyboard is on
import QtQuick
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: bar
    default property alias content: row.data
    readonly property real past: Math.max(0, view.contentWidth - view.width)     // what does not fit
    implicitHeight: 44
    color: Theme.panel
    Accessible.role: Accessible.ToolBar

    function scrollBy(dx) { glide.stop(); view.contentX = Math.max(0, Math.min(past, view.contentX + dx)) }
    function glideBy(dx) { glide.to = Math.max(0, Math.min(past, view.contentX + dx)); glide.restart() }
    onPastChanged: if (view.contentX > past) view.contentX = past

    Flickable {
        id: view
        anchors.fill: parent
        contentWidth: row.width + 20
        contentHeight: height
        interactive: false          // a slider that is dragged must not take the toolbar along
        clip: true
        RowLayout {
            id: row
            x: 10
            height: view.height
            width: Math.max(view.width - 20, implicitWidth)
            spacing: 6
        }
    }
    NumberAnimation { id: glide; target: view; property: "contentX"; duration: 160; easing.type: Easing.OutCubic }
    WheelHandler {
        enabled: bar.past > 0
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        orientation: Qt.Vertical
        onWheel: (e) => bar.scrollBy(-(e.angleDelta.x || e.angleDelta.y) / 2)
    }
    Connections {
        target: bar.Window.window
        function onActiveFocusItemChanged() {
            const item = bar.Window.activeFocusItem
            let up = item
            while (up && up !== row) up = up.parent
            if (!up || bar.past <= 0) return
            const x = item.mapToItem(row, 0, 0).x
            if (x < view.contentX + 30) bar.glideBy(x - 30 - view.contentX)
            else if (x + item.width > view.contentX + view.width - 40) bar.glideBy(x + item.width - view.contentX - view.width + 40)
        }
    }
    component End: Rectangle {
        id: end
        property bool last: false
        anchors.right: last ? parent.right : undefined
        anchors.left: last ? undefined : parent.left
        width: 30
        height: parent.height
        color: Theme.panel
        Rectangle { x: end.last ? 0 : parent.width - 1; width: 1; height: parent.height; color: Theme.border }
        HIconButton {
            anchors.centerIn: parent
            implicitWidth: 26
            iconName: end.last ? "right" : "left"
            iconSize: 14
            focusPolicy: Qt.NoFocus
            tip: "More tools\nThe window is too narrow for all of them. The mouse wheel scrolls too"
            onClicked: bar.glideBy((end.last ? 1 : -1) * view.width * 0.6)
        }
    }
    End { visible: view.contentX > 1 }
    End { last: true; visible: view.contentX < bar.past - 1 }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
}
