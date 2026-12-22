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

    function reload() { allProjects = Studio.projects() }
    function filtered() {
        const q = search.text.trim().toLowerCase()
        let list = allProjects.filter(p => !q || (p.title + " " + p.tags.join(" ") + " " + p.meta + " " + p.notes).toLowerCase().indexOf(q) >= 0)
        if (sort.currentIndex === 1) list.sort((a, b) => a.title.localeCompare(b.title))
        else if (sort.currentIndex === 2) list.sort((a, b) => a.bpm - b.bpm)
        return list
    }
    onVisibleChanged: if (visible) reload()
    Keys.onEscapePressed: if (Studio.projectTitle !== "") closeRequested()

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
                HButton { Layout.fillWidth: true; text: "Back to studio"; visible: Studio.projectTitle !== ""; onClicked: home.closeRequested() }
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
                RowLayout {
                    Layout.leftMargin: 24
                    Layout.rightMargin: 24
                    spacing: 6
                    HTextField {
                        id: search
                        Layout.fillWidth: true
                        placeholderText: "Search projects by name, tag, key or notes"
                        leftPadding: 30
                        Icon { x: 9; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 14; color: Theme.textDim }
                    }
                    HComboBox { id: sort; implicitWidth: 140; model: ["Last modified", "Name", "Tempo"] }
                    Item { width: 8 }
                    HButton { text: "New project"; primary: true; onClicked: home.page = 1 }
                    HButton { text: "Open…"; tip: "Open a project file from another folder"; onClicked: Studio.openFileDialog() }
                    HButton { text: "Show folder"; tip: "Opens the folder of your projects"; onClicked: Studio.showProjectsFolder() }
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.leftMargin: 24
                    Layout.rightMargin: 24
                    Layout.bottomMargin: 18
                    radius: 10
                    color: Theme.dark ? Qt.lighter(Theme.panel, 1.05) : "#ffffff"
                    border.width: 1
                    border.color: Theme.border
                    clip: true
                    HListView {
                        id: projectList
                        anchors.fill: parent
                        anchors.margins: 4
                        model: home.filtered()
                        clip: true
                        delegate: ProjectRow {
                            width: projectList.width
                            project: modelData
                            onOpen: Studio.openProject(modelData.path)
                        }
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: projectList.count === 0
                        horizontalAlignment: Text.AlignHCenter
                        text: home.allProjects.length ? "No project matches the search." : "No projects yet.\nClick “New project” to start your first track."
                        font.family: Theme.fontFamily
                        font.pointSize: Theme.fontSize
                        color: Theme.textDim
                    }
                }
            }

            // ---- New project ----
            NewProjectPage {
                onCancel: home.page = 0
            }
        }
    }
}
