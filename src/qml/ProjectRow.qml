// A project in the list of the welcome screen: its picture, name and tags, details, date
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.ItemDelegate {
    id: row
    property var project
    signal open()
    implicitHeight: 54
    hoverEnabled: true
    onClicked: open()
    Keys.onReturnPressed: open()
    Keys.onEnterPressed: open()

    background: Rectangle { radius: 7; color: row.hovered || row.activeFocus ? Theme.hover : "transparent" }
    contentItem: Item {
        Rectangle {
            id: screen
            x: 6
            anchors.verticalCenter: parent.verticalCenter
            width: 84; height: 38; radius: 5
            color: Theme.field
            SongPicture { id: picture; anchors.fill: parent; anchors.margins: 4; source: row.project.path }
            Text { anchors.centerIn: parent; visible: picture.empty; text: row.project.initials; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
        }
        Column {
            anchors.left: screen.right
            anchors.leftMargin: 12
            anchors.right: pin.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Row {
                spacing: 8
                Text { text: row.project.title; textFormat: Text.PlainText; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 0.5; font.weight: Font.DemiBold; color: Theme.text }
                Text { visible: row.project.autosave; text: "Unsaved work"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1; font.weight: Font.DemiBold; color: "#e5a72b"; anchors.verticalCenter: parent.verticalCenter }
                Repeater {
                    model: row.project.tags
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: tagText.implicitWidth + 12; height: 17; radius: 8
                        color: Theme.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.05)
                        Text { id: tagText; anchors.centerIn: parent; text: modelData; textFormat: Text.PlainText; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1.5; color: Theme.textDim }
                    }
                }
            }
            Text {
                width: parent.width
                text: row.project.meta + "    " + row.project.folder
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize - 0.5
                color: Theme.textDim
            }
        }
        HIconButton {
            id: pin
            visible: row.hovered || row.project.pinned
            anchors.right: when.left
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            iconName: "star"
            checked: row.project.pinned
            tip: row.project.pinned ? "Unpin" : "Pin at the top"
            onClicked: Studio.pinProject(row.project.path, !row.project.pinned)
        }
        Text {
            id: when
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            text: row.project.open ? "Open now" : row.project.when
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize - 0.5
            color: Theme.textDim
        }
    }
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: menu.popup() }
    ProjectMenu { id: menu; project: row.project; onOpenRequested: row.open() }
}
