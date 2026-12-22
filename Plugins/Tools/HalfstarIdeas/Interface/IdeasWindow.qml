// The ideas that were kept, and the bars of the loop section to keep
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property var controller
    readonly property bool taken: controller && nameField.text.trim() !== "" && (controller.list, controller.exists(nameField.text))
    title: "My ideas"
    width: 580
    onClosed: if (controller) controller.stop()
    Connections { target: dlg.controller; function onOpenRequested() { nameField.text = dlg.controller.suggested; dlg.open() } }

    component Info: Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }

    Info { text: "Keep the bars of the loop section with their tracks, their instruments and their effects, for any other song." }
    RowLayout {
        spacing: 8
        Text { text: "Keep " + (dlg.controller ? dlg.controller.place.toLowerCase() : "") + " as"; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
        HTextField { id: nameField; Layout.fillWidth: true; maximumLength: 60 }
        HButton { text: dlg.taken ? "Replace" : "Keep"; enabled: nameField.text.trim() !== ""; tip: dlg.taken ? "Replace\nYou already have an idea with this name" : ""; onClicked: dlg.controller.keep(nameField.text) }
    }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 280
        radius: 8
        color: Theme.field
        border.width: 1
        border.color: Theme.border
        Info { visible: list.count === 0; anchors.centerIn: parent; width: parent.width - 60; horizontalAlignment: Text.AlignHCenter; text: "Nothing yet. A loop that does not fit in this song may be the beginning of another one." }
        HListView {
            id: list
            anchors.fill: parent
            anchors.margins: 6
            clip: true
            model: dlg.controller ? dlg.controller.list : []
            delegate: Rectangle {
                id: row
                width: list.width - 8
                height: 46
                radius: 6
                color: over.hovered ? Theme.hover : "transparent"
                HoverHandler { id: over }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 6
                    anchors.rightMargin: 8
                    spacing: 8
                    HIconButton { iconName: "play"; enabled: modelData.listen; tip: "Listen"; onClicked: dlg.controller.listen(modelData.name) }
                    ColumnLayout {
                        spacing: 0
                        Layout.fillWidth: true
                        Text { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; text: modelData.name; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
                        Text { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; text: modelData.about; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
                    }
                    HIconButton { iconName: "trash"; tip: "Delete\nMoves it to the recycle bin. Songs that use it are not changed"; onClicked: dlg.controller.remove(modelData.name) }
                    HButton { text: "Add"; tip: "Add\nWhere the loop section begins, on tracks of its own. An empty song takes its tempo and its key too"; onClicked: if (dlg.controller.add(modelData.name)) dlg.close() }
                }
            }
        }
    }
    HCheckBox { text: "In the key of this song"; tip: "In the key of this song\nIts notes and its melodic recordings are moved. Drums stay as they are"; checked: dlg.controller && dlg.controller.inKey; onToggled: dlg.controller.inKey = checked }
    Info { visible: text !== ""; color: "#e5484d"; text: dlg.controller ? dlg.controller.problem : "" }

    buttons: [
        HButton { text: "Stop"; iconName: "stop"; onClicked: dlg.controller.stop() },
        Item { Layout.fillWidth: true },
        HButton { text: "Close"; onClicked: dlg.close() }
    ]
}
