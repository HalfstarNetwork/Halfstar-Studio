// Welcome screen (like an IDE): projects list and the New project page
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: home
    color: Theme.panel
    property int page: 0          // 0 projects, 1 new project
    property var allProjects: []
    signal closeRequested()

    function showProjects() {
        if (visible) reload()       // it does by itself when it appears
        else search.text = ""
        page = 0
        visible = true
    }
    function reload() { allProjects = Studio.projects() }
    function filtered() {
        const q = search.text.trim().toLowerCase()
        let list = allProjects.filter(p => !q || (p.title + " " + p.tags.join(" ") + " " + p.meta + " " + p.notes).toLowerCase().indexOf(q) >= 0)
        if (sort.currentIndex === 1) list.sort((a, b) => a.title.localeCompare(b.title))
        else if (sort.currentIndex === 2) list.sort((a, b) => a.bpm - b.bpm)
        // (the order is kept among the pinned ones, and among the others)
        return list.filter(p => p.pinned).concat(list.filter(p => !p.pinned))
    }
    property bool asList: Prefs.value("ui/homeList", false) === true || Prefs.value("ui/homeList", false) === "true"
    onAsListChanged: Prefs.setValue("ui/homeList", asList)
    function openNew(id) { newPage.choose(id); page = 1 }
    // There is a song to go back to, saved or not
    property bool entered: false
    readonly property bool canReturn: entered || Studio.modified
    onVisibleChanged: {
        if (visible) { Studio.leaveEditor(); reload() }
        else { entered = true; Listen.stop() }
    }
    onPageChanged: Listen.stop()
    Keys.onEscapePressed: if (canReturn) closeRequested()

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ---- Sidebar ----
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 230
            color: Theme.window
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                anchors.topMargin: 18
                spacing: 2
                RowLayout {
                    spacing: 10
                    Image { source: "qrc:/icons/halfstar.png"; sourceSize: Qt.size(126, 126); mipmap: true; Layout.preferredWidth: 42; Layout.preferredHeight: 42 }
                    ColumnLayout {
                        spacing: 0
                        Text { text: "Halfstar Studio"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 1; font.weight: Font.DemiBold; color: Theme.text }
                        Text { text: Studio.version + " " + Studio.channel; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5; color: Theme.textDim }
                    }
                }
                Item { Layout.preferredHeight: 18 }
                SideItem { text: "Projects"; iconName: "folder"; active: home.page === 0; onClicked: home.page = 0 }
                SideItem { text: "New project"; iconName: "plus"; active: home.page === 1; onClicked: home.page = 1 }
                SideItem { text: "Open a file…"; iconName: "save"; tip: "A project from another folder"; onClicked: Studio.openFileDialog() }
                SideItem { text: "Show the folder"; iconName: "link"; tip: "Opens the folder of your projects"; onClicked: Studio.showProjectsFolder() }
                Item { Layout.fillHeight: true }
                T.AbstractButton {
                    id: account
                    Layout.fillWidth: true
                    Layout.bottomMargin: 6
                    implicitHeight: 40
                    hoverEnabled: true
                    contentItem: RowLayout {
                        spacing: 10
                        AccountPicture { Layout.leftMargin: 8; size: 26 }
                        Text {
                            Layout.fillWidth: true
                            text: Account.connected ? Account.name || "Halfstar account" : Account.signingIn ? "Signing in…" : "Sign in with Halfstar"
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font.family: Theme.fontFamily
                            font.pointSize: Theme.fontSize
                            color: Theme.text
                        }
                    }
                    background: Rectangle { radius: 7; color: account.down || accountMenu.visible ? Theme.selection : account.hovered ? Theme.hover : "transparent" }
                    onClicked: accountMenu.visible ? accountMenu.close() : accountMenu.open()
                    AccountMenu { id: accountMenu; x: 0; y: -height - 6 }
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: home.page

            // ---- Projects ----
            ColumnLayout {
                spacing: 12
                Item { Layout.preferredHeight: 6 }
                // A new song in one click, while nothing is being searched and there is room
                RowLayout {
                    id: starts
                    visible: search.text === "" && (home.height >= 600 || home.allProjects.length === 0)
                    Layout.leftMargin: 24
                    Layout.rightMargin: 24
                    Heading { text: "Start something new" }
                    Item { Layout.fillWidth: true }
                    HButton { flat: true; text: "All templates"; onClicked: home.page = 1 }
                }
                Row {
                    id: strip
                    visible: starts.visible
                    Layout.fillWidth: true
                    Layout.leftMargin: 24
                    Layout.rightMargin: 24
                    Layout.preferredHeight: 132
                    spacing: 12
                    readonly property int fit: Math.max(1, Math.floor((width + spacing) / (172 + spacing)))
                    Repeater {
                        model: strip.visible ? Studio.quickTemplates(strip.fit) : []
                        SongCard {
                            width: (strip.width - strip.spacing * (strip.fit - 1)) / strip.fit
                            height: 132
                            source: modelData.id === "" ? "" : "template:" + modelData.id
                            title: modelData.name
                            detail: modelData.description
                            onClicked: home.openNew(modelData.id)
                        }
                    }
                }
                RowLayout {
                    Layout.leftMargin: home.width >= 1000 ? 24 : 8
                    Layout.rightMargin: 24
                    Layout.topMargin: starts.visible ? 10 : 0
                    spacing: 6
                    // (not with visible: the row would keep no place for it once it is shown)
                    Heading { text: home.width >= 1000 ? "Your projects" : ""; Layout.rightMargin: 10; Layout.preferredWidth: text ? implicitWidth : 0 }
                    HTextField {
                        id: search
                        Layout.fillWidth: true
                        placeholderText: "Search by name, tag, key or notes"
                        leftPadding: 30
                        onAccepted: { const list = home.filtered(); if (text && list.length) Studio.openProject(list[0].path) }
                        Keys.onEscapePressed: (e) => { if (text) text = ""; else e.accepted = false }
                        Icon { x: 9; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 14; color: Theme.textDim }
                    }
                    HComboBox { id: sort; implicitWidth: 140; model: ["Last modified", "Name", "Tempo"] }
                    HIconButton { iconName: "grid"; checkable: true; checked: !home.asList; tip: "Cards"; onClicked: { home.asList = false; checked = Qt.binding(() => !home.asList) } }
                    HIconButton { contentItem: Item { Column { anchors.centerIn: parent; spacing: 3; Repeater { model: 3; Rectangle { width: 14; height: 2; radius: 1; color: home.asList ? Theme.accent : Theme.text } } } }
                        checkable: true; checked: home.asList; tip: "List\nSmaller, with the folder of each project"; onClicked: { home.asList = true; checked = Qt.binding(() => home.asList) } }
                }
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.leftMargin: 24
                    Layout.rightMargin: 12
                    Layout.bottomMargin: 8
                    CardGrid {
                        id: cards
                        anchors.fill: parent
                        visible: !home.asList
                        model: visible ? home.filtered() : []
                        delegate: Item {
                            id: cell
                            width: cards.cellWidth
                            height: cards.cellHeight
                            readonly property var project: modelData
                            SongCard {
                                id: projectCard
                                width: parent.width - cards.gap
                                height: parent.height - cards.gap
                                source: cell.project.path
                                title: cell.project.title
                                detail: cell.project.meta
                                note: cell.project.open ? "Open now" : cell.project.when
                                badge: cell.project.autosave ? "Unsaved work" : ""
                                iconName: "song"
                                onClicked: Studio.openProject(cell.project.path)
                                HIconButton {
                                    visible: projectCard.hovered || cell.project.pinned
                                    iconName: "star"
                                    checked: cell.project.pinned
                                    tip: cell.project.pinned ? "Unpin" : "Pin at the top"
                                    onClicked: Studio.pinProject(cell.project.path, !cell.project.pinned)
                                }
                            }
                            TapHandler { acceptedButtons: Qt.RightButton; onTapped: menu.popup() }
                            ProjectMenu { id: menu; project: cell.project; onOpenRequested: Studio.openProject(cell.project.path) }
                        }
                    }
                    HListView {
                        id: projectList
                        anchors.fill: parent
                        visible: home.asList
                        model: visible ? home.filtered() : []
                        delegate: ProjectRow {
                            width: projectList.width - 12
                            project: modelData
                            onOpen: Studio.openProject(modelData.path)
                        }
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: cards.count + projectList.count === 0
                        horizontalAlignment: Text.AlignHCenter
                        text: home.allProjects.length ? "No project matches the search." : "Your projects will be here.\nPick a template to start your first song."
                        font.family: Theme.fontFamily
                        font.pointSize: Theme.fontSize
                        color: Theme.textDim
                    }
                }
            }

            // ---- New project ----
            NewProjectPage {
                id: newPage
                onCancel: home.page = 0
            }
        }
    }

    component Heading: Text {
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize + 2
        font.weight: Font.DemiBold
        color: Theme.text
    }
}
