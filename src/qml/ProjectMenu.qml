// What can be done with a project of the welcome screen
import QtQuick
import Halfstar.Core

HMenu {
    id: menu
    property var project
    signal openRequested()
    HMenuItem { text: "Open"; onTriggered: menu.openRequested() }
    HMenuItem { text: menu.project.pinned ? "Unpin" : "Pin at the top"; onTriggered: Studio.pinProject(menu.project.path, !menu.project.pinned) }
    HMenuSeparator {}
    HMenuItem { text: "Edit info…"; onTriggered: Studio.editProjectInfo(menu.project.path) }
    HMenuItem { text: "Rename…"; onTriggered: Studio.renameProject(menu.project.path) }
    HMenuItem { text: "Duplicate"; onTriggered: Studio.duplicateProject(menu.project.path) }
    HMenuItem { text: "Show in folder"; onTriggered: Studio.showProjectFolder(menu.project.path) }
    HMenuSeparator {}
    HMenuItem { text: "Move to Recycle Bin"; onTriggered: Studio.trashProject(menu.project.path) }
}
