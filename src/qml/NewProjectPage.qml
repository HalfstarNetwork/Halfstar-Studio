// New project: a template picked among pictures of what it holds, then a name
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
    property string chosen: shown.length ? shown[0].id : ""
    property bool named: false          // the name was typed: it stays when another template is chosen
    readonly property var shown: category !== "All" ? templates.filter(t => t.category === category)
        : templates.filter(t => t.category === "Start").concat(templates.filter(t => t.category !== "Start"))      // from scratch first

    function choose(id) {
        category = "All"
        chosen = id
        suggest()
        nameField.forceActiveFocus()
        nameField.selectAll()
    }
    function suggest() {
        const t = templates.find(t => t.id === chosen)
        if (t && !named) nameField.text = t.id === "" ? "New project" : t.name + " idea"
    }
    function create() { if (Studio.createProject(nameField.text, chosen)) { named = false; suggest() } }
    Component.onCompleted: suggest()
    Connections {
        target: ProjectFiles
        function onTemplatesChanged() {
            page.categories = Studio.templateCategories()
            page.templates = Studio.templates()
            if (!page.templates.some(t => t.id === page.chosen)) { page.chosen = ""; page.suggest() }
        }
    }

    spacing: 12
    Item { Layout.preferredHeight: 6 }
    Flow {
        Layout.fillWidth: true
        Layout.leftMargin: 24
        Layout.rightMargin: 24
        spacing: 6
        Repeater {
            model: page.categories
            FilterChip {
                text: modelData
                checked: page.category === modelData
                onClicked: page.category = modelData
            }
        }
    }
    CardGrid {
        id: cards
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.leftMargin: 24
        Layout.rightMargin: 12
        model: page.shown
        delegate: Item {
            id: cell
            width: cards.cellWidth
            height: cards.cellHeight
            readonly property var entry: modelData
            SongCard {
                id: card
                width: parent.width - cards.gap
                height: parent.height - cards.gap
                source: cell.entry.id === "" ? "" : "template:" + cell.entry.id
                title: cell.entry.name
                detail: cell.entry.description
                chosen: page.chosen === cell.entry.id
                onClicked: { page.chosen = cell.entry.id; page.suggest() }
                onDoubleClicked: page.create()
                HIconButton {
                    visible: card.hovered && ProjectFiles.isUserTemplate(cell.entry.id)
                    iconName: "trash"
                    tip: "Delete this template"
                    onClicked: ProjectFiles.removeTemplate(cell.entry.id)
                }
                Tip { text: card.title + "\n" + card.detail; on: card.hovered && !card.down }
            }
        }
    }
    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
    RowLayout {
        Layout.leftMargin: 24
        Layout.rightMargin: 24
        Layout.bottomMargin: 14
        spacing: 10
        Text { text: "Name"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; color: Theme.textDim }
        HTextField { id: nameField; Layout.fillWidth: true; onTextEdited: page.named = text !== ""; onAccepted: page.create() }
        HButton { text: "Cancel"; onClicked: page.cancel() }
        HButton { text: "Create"; primary: true; onClicked: page.create() }
    }
}
