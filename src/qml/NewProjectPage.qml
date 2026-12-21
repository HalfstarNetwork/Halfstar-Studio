// New project: a name, then a template picked by category
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

ColumnLayout {
    id: page
    signal cancel()
    property var templates: Studio.templates()
    property var categories: Studio.templateCategories()
    property string category: "All"
    property int selected: 0
    readonly property var shown: templates.filter(t => category === "All" || t.category === category)

    function create() {
        const t = shown[selected]
        if (t) Studio.createProject(nameField.text, t.id)
    }
    onShownChanged: { selected = 0; updateName() }
    function updateName() {
        const t = shown[selected]
        if (t) nameField.text = t.id === "" ? "New project" : t.name + " idea"
    }
    Component.onCompleted: updateName()
    Connections { target: ProjectFiles; function onTemplatesChanged() { page.categories = Studio.templateCategories(); page.templates = Studio.templates() } }

    spacing: 12
    Item { Layout.preferredHeight: 6 }
    RowLayout {
        Layout.leftMargin: 24
        Layout.rightMargin: 24
        spacing: 10
        Text { text: "Name"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; color: Theme.textDim }
        HTextField { id: nameField; Layout.fillWidth: true; onAccepted: page.create() }
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.leftMargin: 24
        Layout.rightMargin: 24
        radius: 10
        color: Theme.dark ? Qt.lighter(Theme.panel, 1.05) : "#ffffff"
        border.width: 1
        border.color: Theme.border
        clip: true
        RowLayout {
            anchors.fill: parent
            anchors.margins: 1
            spacing: 0
            HListView {
                Layout.preferredWidth: 170
                Layout.fillHeight: true
                Layout.margins: 5
                model: page.categories
                spacing: 2
                delegate: SideItem {
                    width: 160
                    text: modelData
                    iconName: ""
                    active: page.category === modelData
                    onClicked: page.category = modelData
                }
            }
            Rectangle { Layout.fillHeight: true; Layout.preferredWidth: 1; color: Theme.border }
            HListView {
                id: templateList
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 5
                model: page.shown
                clip: true
                spacing: 2
                delegate: T.ItemDelegate {
                    width: templateList.width
                    implicitHeight: 54
                    hoverEnabled: true
                    onClicked: { page.selected = index; page.updateName() }
                    onDoubleClicked: { page.selected = index; page.create() }
                    background: Rectangle { radius: 7; color: index === page.selected ? Theme.selection : parent.hovered ? Theme.hover : "transparent" }
                    HIconButton {
                        visible: parent.hovered && ProjectFiles.isUserTemplate(modelData.id)
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        z: 1
                        iconName: "trash"
                        tip: "Delete this template"
                        onClicked: ProjectFiles.removeTemplate(modelData.id)
                    }
                    contentItem: Column {
                        leftPadding: 12
                        topPadding: 8
                        spacing: 3
                        Row {
                            spacing: 8
                            Text { text: modelData.name; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 0.5; font.weight: Font.DemiBold; color: Theme.text }
                            Text { visible: modelData.genre !== modelData.name; text: modelData.genre; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                        }
                        Text { text: modelData.description; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5; color: Theme.textDim }
                    }
                }
            }
        }
    }
    RowLayout {
        Layout.leftMargin: 24
        Layout.rightMargin: 24
        Layout.bottomMargin: 18
        Item { Layout.fillWidth: true }
        HButton { text: "Cancel"; onClicked: page.cancel() }
        HButton { text: "Create"; primary: true; onClicked: page.create() }
    }
}
