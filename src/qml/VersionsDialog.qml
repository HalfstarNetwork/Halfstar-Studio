// Versions kept at every save; restoring opens that version
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    title: "Versions"
    width: 460
    property var list: []
    onAboutToShow: { list = Studio.versions(); view.currentIndex = -1 }

    Text {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: Studio.hasProjectFile() ? "A copy is kept every time you save. Restoring opens that version; save to keep it."
                                      : "Save the project once to start keeping versions."
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 280
        radius: 8
        color: Theme.field
        border.width: 1
        border.color: Theme.border
        ListView {
            id: view
            anchors.fill: parent
            anchors.margins: 4
            clip: true
            model: dlg.list
            T.ScrollBar.vertical: T.ScrollBar {}
            delegate: Rectangle {
                width: view.width
                height: 30
                radius: 6
                color: view.currentIndex === index ? Theme.accent : (vh.hovered ? Theme.hover : "transparent")
                HoverHandler { id: vh }
                Text { anchors.verticalCenter: parent.verticalCenter; x: 10; text: modelData.label; color: view.currentIndex === index ? "#ffffff" : Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                MouseArea {
                    anchors.fill: parent
                    onClicked: view.currentIndex = index
                    onDoubleClicked: { Studio.restoreVersion(modelData.path); dlg.close() }
                }
            }
            Text { anchors.centerIn: parent; visible: view.count === 0; text: "No version yet."; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
        }
    }
    buttons: [
        Item { Layout.fillWidth: true },
        HButton { text: "Close"; onClicked: dlg.close() },
        HButton {
            primary: true
            enabled: view.currentIndex >= 0
            text: "Restore"
            onClicked: { Studio.restoreVersion(dlg.list[view.currentIndex].path); dlg.close() }
        }
    ]
}
