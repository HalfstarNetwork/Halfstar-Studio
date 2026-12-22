// Under an editor: horizontal scroll bar, then the zoom of the width and of the height
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: footer
    property var canvas
    implicitHeight: 24
    color: Theme.panel
    Rectangle { width: parent.width; height: 1; color: Theme.border }

    component Zoom: RowLayout {
        id: zoom
        property string iconName
        property string tip
        property real value: 0
        signal moved(real v)
        spacing: 4
        Icon { name: zoom.iconName; size: 14; Layout.preferredWidth: 14; Layout.preferredHeight: 14; color: Theme.textDim }
        T.Slider {
            id: slider
            implicitWidth: 84
            implicitHeight: 20
            value: zoom.value
            focusPolicy: Qt.NoFocus
            onMoved: zoom.moved(value)
            background: Rectangle { x: 0; anchors.verticalCenter: parent.verticalCenter; width: slider.width; height: 3; radius: 1.5; color: Theme.controlHover }
            handle: Rectangle {
                x: slider.visualPosition * (slider.width - width)
                anchors.verticalCenter: parent.verticalCenter
                width: 8; height: 14; radius: 2
                color: slider.pressed ? Theme.accent : slider.hovered ? Theme.text : Theme.textDim
            }
            Tip { text: zoom.tip; on: slider.hovered && !slider.pressed }
            WheelHandler { onWheel: (e) => zoom.moved(slider.value + e.angleDelta.y / 120 * 0.05) }
        }
    }
    RowLayout {
        anchors.fill: parent
        anchors.topMargin: 1
        anchors.leftMargin: footer.canvas ? footer.canvas.leftMargin : 0
        anchors.rightMargin: 8
        spacing: 10
        CanvasScrollBar { Layout.fillWidth: true; Layout.preferredHeight: 12; canvas: footer.canvas; orientation: Qt.Horizontal; opacity: size < 1 ? 1 : 0; visible: true }
        Zoom {
            visible: footer.canvas && footer.canvas.zoomX >= 0
            iconName: "zoom-x"; tip: "Zoom in width  (Ctrl+wheel)"
            value: footer.canvas ? footer.canvas.zoomX : 0
            onMoved: (v) => footer.canvas.zoomX = v
        }
        Zoom {
            visible: footer.canvas && footer.canvas.zoomY >= 0
            iconName: "zoom-y"; tip: "Zoom in height  (Alt+wheel)"
            value: footer.canvas ? footer.canvas.zoomY : 0
            onMoved: (v) => footer.canvas.zoomY = v
        }
        HIconButton { visible: footer.canvas && footer.canvas.zoomX >= 0; implicitWidth: 22; implicitHeight: 20; iconName: "fit"; iconSize: 13; tip: "Fit\nZooms to show everything"; onClicked: footer.canvas.zoomToFit() }
    }
}
