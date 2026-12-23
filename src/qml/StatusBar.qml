import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

Rectangle {
    implicitHeight: 24
    color: Theme.window
    Rectangle { width: parent.width; height: 1; color: Theme.border }
    Text {
        id: said
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.right: drawn.left
        anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        text: Studio.status
        elide: Text.ElideRight
        HoverHandler { id: saidHover }
        Tip { on: saidHover.hovered && said.truncated; text: said.text }
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 0.5
        color: Theme.textDim
    }
    // Drawn by plugins
    Row {
        id: drawn
        anchors.right: cpu.left
        anchors.rightMargin: 14
        height: parent.height
        spacing: 12
        Repeater {
            model: Plugins.views("status")
            Loader { Component.onCompleted: setSource(modelData.file, { controller: modelData.controller }) }
        }
    }
    Text {
        id: cpu
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        text: "CPU " + Studio.cpu + " %"
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 0.5
        color: Studio.cpu >= 80 ? "#ff453a" : Studio.cpu >= 55 ? "#ffb340" : Theme.textDim
        HoverHandler { id: cpuHover }
        Tip { on: cpuHover.hovered; text: "Processor\nHow hard the audio engine works. If it gets high, use a larger buffer in Settings › Audio." }
    }
}
