// Build a song from the loop section: its form, and what each track does in each section
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property var controller
    readonly property var rows: controller ? controller.rows : []
    readonly property var sections: controller ? controller.sections : []
    readonly property int rowHeight: 24
    readonly property int nameWidth: 150
    // Columns are as wide as their section is long, and fill the window when there is room
    function columnWidth(bars) { return Math.max(68, Math.min(150, bars * 5)) }
    readonly property real stretch: Math.max(1, (view.width - nameWidth - 3 * sections.length) / Math.max(1, sections.reduce((w, s) => w + columnWidth(s.bars), 0)))
    title: "Build a song"
    width: Math.min(980, parent ? parent.width - 40 : 980)
    Connections { target: dlg.controller; function onOpenRequested() { dlg.open() } }

    component Info: Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }

    Info { text: "The bars of the loop section are laid out as a whole song. Choose a form, then click the squares to decide who plays where: from the start, from halfway, or not at all." }
    RowLayout {
        spacing: 6
        Repeater {
            model: dlg.controller ? dlg.controller.forms : []
            FilterChip { text: modelData.name; tip: modelData.name + "\n" + modelData.hint; implicitHeight: 28; checked: dlg.controller.form === index; onClicked: dlg.controller.form = index }
        }
        FilterChip {
            text: "Like a song…"
            iconName: "folder"
            implicitHeight: 28
            tip: "Like a song…\nChoose a finished song that you like: its parts are heard, and yours takes the same form. Nothing of its music is used"
            onClicked: dlg.controller.chooseSong()
        }
        Item { implicitWidth: 8 }
        HCheckBox { text: "Shorter"; tip: "Shorter\nSections of half the length, for a song of about two minutes"; checked: dlg.controller && dlg.controller.shorter; onToggled: dlg.controller.shorter = checked }
        Item { Layout.fillWidth: true }
        Text { text: dlg.controller ? dlg.controller.length : ""; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
    }

    Info { visible: text !== ""; color: "#e5484d"; text: dlg.controller ? dlg.controller.problem : "" }

    // ---- Who plays where ----
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: Math.min(view.contentHeight + 16, Math.max(160, (dlg.parent ? dlg.parent.height : 700) - 330))
        radius: 8
        color: Theme.field
        border.width: 1
        border.color: Theme.border
        HFlickable {
            id: view
            anchors.fill: parent
            anchors.margins: 8
            contentWidth: grid.width
            contentHeight: grid.height
            Row {
                id: grid
                spacing: 3
                Column {
                    width: dlg.nameWidth
                    spacing: 3
                    Item { width: 1; height: 38 }
                    Repeater {
                        model: dlg.rows
                        Item {
                            width: dlg.nameWidth
                            height: dlg.rowHeight
                            Rectangle { width: 4; height: 16; radius: 2; color: modelData.color; anchors.verticalCenter: parent.verticalCenter }
                            Text {
                                x: 11
                                width: parent.width - 16
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: modelData.name
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pointSize: Theme.fontSize
                            }
                            HoverHandler { id: over }
                            Tip { on: over.hovered; text: modelData.name + "\nTreated as: " + modelData.part }
                        }
                    }
                }
                Repeater {
                    model: dlg.sections
                    Column {
                        id: column
                        required property var modelData
                        required property int index
                        width: Math.floor(dlg.columnWidth(modelData.bars) * dlg.stretch)
                        spacing: 3
                        T.AbstractButton {
                            id: head
                            width: parent.width
                            height: 38
                            hoverEnabled: true
                            focusPolicy: Qt.NoFocus
                            background: Rectangle { radius: 5; color: column.modelData.color; opacity: head.hovered ? 1 : 0.85 }
                            contentItem: Column {
                                topPadding: 3
                                Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; textFormat: Text.PlainText; text: column.modelData.name; color: "#15151d"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1; font.weight: Font.DemiBold }
                                Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: column.modelData.bars + (column.modelData.bars > 1 ? " bars" : " bar"); color: "#15151d"; opacity: 0.75; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 2 }
                            }
                            onClicked: { menu.section = column.index; menu.popup() }
                            Tip { on: head.hovered && !head.down; text: column.modelData.name + "\nClick to change its name, its length or its place" }
                        }
                        Repeater {
                            model: column.modelData.cells
                            T.AbstractButton {
                                id: cell
                                required property int modelData
                                required property int index
                                readonly property color tint: dlg.rows[index] ? dlg.rows[index].color : Theme.accent
                                width: column.width
                                height: dlg.rowHeight
                                hoverEnabled: true
                                focusPolicy: Qt.NoFocus
                                background: Rectangle {
                                    radius: 4
                                    color: cell.hovered ? Theme.hover : Theme.control
                                    Rectangle {
                                        visible: cell.modelData > 0
                                        radius: 4
                                        color: cell.tint
                                        opacity: cell.hovered ? 1 : 0.85
                                        height: parent.height
                                        x: cell.modelData === 2 ? parent.width / 2 : 0
                                        width: parent.width - x
                                    }
                                }
                                onClicked: dlg.controller.toggle(column.index, index)
                                Tip { on: cell.hovered && !cell.down; text: (dlg.rows[cell.index] ? dlg.rows[cell.index].name : "") + "\n" + ["Does not play here", "Plays from the start", "Comes in halfway"][cell.modelData] + ". Click to change it" }
                            }
                        }
                    }
                }
            }
        }
    }
    HMenu {
        id: menu
        property int section: 0
        HMenu {
            id: nameMenu
            title: "Name"
            Instantiator {
                model: dlg.controller ? dlg.controller.names : []
                delegate: HMenuItem { text: modelData; onTriggered: dlg.controller.rename(menu.section, modelData) }
                onObjectAdded: (i, item) => nameMenu.insertItem(i, item)
                onObjectRemoved: (i, item) => nameMenu.removeItem(item)
            }
        }
        HMenu {
            id: lengthMenu
            title: "Length"
            Instantiator {
                model: [1, 2, 4, 8, 12, 16, 24, 32]
                delegate: HMenuItem { text: modelData + (modelData > 1 ? " bars" : " bar"); onTriggered: dlg.controller.setBars(menu.section, modelData) }
                onObjectAdded: (i, item) => lengthMenu.insertItem(i, item)
                onObjectRemoved: (i, item) => lengthMenu.removeItem(item)
            }
        }
        HMenuSeparator {}
        HMenuItem { text: "Move left"; enabled: menu.section > 0; onTriggered: dlg.controller.moveSection(menu.section, -1) }
        HMenuItem { text: "Move right"; enabled: menu.section < dlg.sections.length - 1; onTriggered: dlg.controller.moveSection(menu.section, 1) }
        HMenuItem { text: "Duplicate"; onTriggered: dlg.controller.duplicateSection(menu.section) }
        HMenuItem { text: "Remove"; enabled: dlg.sections.length > 1; onTriggered: dlg.controller.removeSection(menu.section) }
    }

    RowLayout {
        spacing: 10
        Text { text: "Before a chorus or a drop"; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
        HComboBox {
            implicitWidth: 230
            model: ["Everything goes on", "The drums stop for a beat", "Drums and bass stop for a bar", "A drum fill leads to it"]
            currentIndex: dlg.controller ? dlg.controller.breath : 1
            onActivated: (i) => dlg.controller.breath = i
            tip: "Before a chorus or a drop\nA short silence, or a snare that plays faster and faster, makes what comes after it land harder"
        }
        Item { Layout.fillWidth: true }
        HCheckBox {
            text: "Keep what is in the Arrangement"
            checked: dlg.controller && dlg.controller.after
            onToggled: dlg.controller.after = checked
            tip: "Keep what is in the Arrangement\nThe song is written after it. Otherwise it takes its place"
        }
    }
    Info { visible: dlg.controller && dlg.controller.more && !dlg.controller.after; color: "#e08a2c"; text: "The Arrangement holds more than the loop section: it will be replaced by the new song. Undo brings it back." }

    buttons: [
        Item { Layout.fillWidth: true },
        HButton { text: "Cancel"; onClicked: dlg.close() },
        HButton { primary: true; iconName: "song"; text: "Build the song"; onClicked: { dlg.close(); dlg.controller.build() } }
    ]
}
