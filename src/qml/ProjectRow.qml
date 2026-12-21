// A project in the welcome screen: initials badge, name and tags, details, date
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.ItemDelegate {
    id: row
    property var project
    signal open()
    implicitHeight: 52
    hoverEnabled: true
    onDoubleClicked: open()
    onClicked: open()

    background: Rectangle { radius: 7; color: row.hovered ? Theme.hover : "transparent" }
    contentItem: Item {
        Rectangle {
            id: badge
            x: 10
            anchors.verticalCenter: parent.verticalCenter
            width: 30; height: 30; radius: 7
            color: row.project.color
            Text { anchors.centerIn: parent; text: row.project.initials; color: "#ffffff"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
        }
        Column {
            anchors.left: badge.right
            anchors.leftMargin: 12
            anchors.right: when.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Row {
                spacing: 8
                Text { text: row.project.title; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 0.5; font.weight: Font.DemiBold; color: Theme.text }
                Text { visible: row.project.autosave; text: "Unsaved work"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1; font.weight: Font.DemiBold; color: "#e5a72b"; anchors.verticalCenter: parent.verticalCenter }
                Repeater {
                    model: row.project.tags
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: tagText.implicitWidth + 12; height: 17; radius: 8
                        color: Theme.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.05)
                        Text { id: tagText; anchors.centerIn: parent; text: modelData; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1.5; color: Theme.textDim }
                    }
                }
            }
            Text {
                width: parent.width
                text: row.project.meta + "    " + row.project.folder
                elide: Text.ElideMiddle
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize - 0.5
                color: Theme.textDim
            }
        }
        Text {
            id: when
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            text: row.project.when
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize - 0.5
            color: Theme.textDim
        }
    }
    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: menu.popup()
    }
    HMenu {
        id: menu
        HMenuItem { text: "Open"; onTriggered: row.open() }
        HMenuItem { text: "Edit info…"; onTriggered: Studio.editProjectInfo(row.project.path) }
        HMenuItem { text: "Rename…"; onTriggered: Studio.renameProject(row.project.path) }
        HMenuItem { text: "Duplicate"; onTriggered: Studio.duplicateProject(row.project.path) }
        HMenuItem { text: "Show in folder"; onTriggered: Studio.showProjectFolder(row.project.path) }
        HMenuSeparator {}
        HMenuItem { text: "Move to Recycle Bin"; onTriggered: Studio.trashProject(row.project.path) }
    }
}
