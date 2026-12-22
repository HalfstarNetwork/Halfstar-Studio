// Who is in the session, in the status bar
import QtQuick
import Halfstar.Core

Row {
    id: bar
    property var controller
    readonly property bool active: controller && controller.state !== "off" && controller.state !== "connecting"
    visible: active
    height: 24
    spacing: 4
    Repeater {
        model: bar.active ? bar.controller.people : []
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 18; height: 18; radius: 9
            color: modelData.color
            Text { anchors.centerIn: parent; text: modelData.initial; textFormat: Text.PlainText; color: "#ffffff"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 2; font.weight: Font.Bold }
            MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; Component.onCompleted: Pointers.use(this, "pointer"); onClicked: bar.controller.openRequested() }
            Tip { on: area.containsMouse; text: modelData.name + (modelData.me ? " (you)" : "") + "\n" + (modelData.where !== "" ? modelData.where : "In the session") }
        }
    }
    Text { anchors.verticalCenter: parent.verticalCenter; visible: bar.controller && bar.controller.state === "reconnecting"; text: "reconnecting…"; color: "#ffb340"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
}
