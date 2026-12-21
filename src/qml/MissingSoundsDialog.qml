// Sounds that the project uses and that are not where they were
import QtQuick
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    title: ProjectFiles.missing.length ? "Missing sounds" : "No sound is missing"
    width: 560
    property string result: ""
    onAboutToShow: result = ""

    Text {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: ProjectFiles.missing.length ? "These sounds were moved, renamed or deleted since the project was saved. The rest of the project is intact: choose a folder where they could be, and the ones inside it are searched too."
                                          : "Every sound of this project is in its place. Saving copies them next to the project, so that it can be moved to another computer."
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }
    Rectangle {
        visible: ProjectFiles.missing.length > 0
        Layout.fillWidth: true
        implicitHeight: Math.min(260, 12 + 42 * ProjectFiles.missing.length)
        radius: 8
        color: Theme.field
        border.width: 1
        border.color: Theme.border
        HListView {
            id: view
            anchors.fill: parent
            anchors.margins: 6
            clip: true
            model: ProjectFiles.missing
            delegate: Column {
                width: view.width
                height: 42
                leftPadding: 8
                topPadding: 4
                Text { text: modelData.name; width: parent.width - 16; elide: Text.ElideMiddle; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                Text { text: modelData.folder; width: parent.width - 16; elide: Text.ElideMiddle; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1.5 }
            }
        }
    }
    Text {
        visible: dlg.result !== ""
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: dlg.result
        color: Theme.text
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }
    buttons: [
        Item { Layout.fillWidth: true },
        HButton { text: ProjectFiles.missing.length ? "Later" : "Close"; onClicked: dlg.close() },
        HButton { visible: ProjectFiles.missing.length > 0; primary: true; text: "Search in a folder…"; onClicked: dlg.result = ProjectFiles.searchFolder() }
    ]
}
