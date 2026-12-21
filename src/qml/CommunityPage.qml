// Packs and plugins made by others: the public registry, inside the plugin window
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

ColumnLayout {
    id: page
    property string kind: "all"
    property var list: []
    function reload() { list = Community.entries(kind, search.text) }
    spacing: 10
    onKindChanged: reload()
    onVisibleChanged: if (visible) { reload(); Community.refresh() }
    Connections { target: Community; function onChanged() { page.reload() } }

    RowLayout {
        spacing: 6
        HTextField { id: search; Layout.fillWidth: true; placeholderText: "Search packs and plugins"; onTextChanged: page.reload() }
        HButton { text: "Add yours…"; iconName: "plus"; onClicked: Community.contribute() }
    }
    Row {
        spacing: 4
        Repeater {
            model: [{ k: "all", n: "All" }, { k: "pack", n: "Packs" }, { k: "plugin", n: "Plugins" }, { k: "vst", n: "Free VSTs" }, { k: "installed", n: "Installed" }]
            FilterChip { text: modelData.n; checked: page.kind === modelData.k; onClicked: page.kind = modelData.k }
        }
    }
    Text { visible: text !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: Community.message; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
    HListView {
        id: cards
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 6
        model: page.list
        delegate: Rectangle {
            width: cards.width - 12
            implicitHeight: Math.max(64, col.implicitHeight + 20)
            radius: 6
            color: Theme.panelAlt
            border.width: 1
            border.color: Theme.border
            Rectangle {
                x: 12; y: 12; width: 38; height: 38; radius: 6
                color: modelData.color
                Icon { anchors.centerIn: parent; name: modelData.icon; size: 22; color: "#ffffff" }
            }
            ColumnLayout {
                id: col
                anchors.left: parent.left; anchors.leftMargin: 62
                anchors.right: actions.left; anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                Text { text: modelData.name; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 0.5; font.weight: Font.DemiBold }
                Text { Layout.fillWidth: true; elide: Text.ElideRight; text: modelData.meta + (modelData.license !== "" ? "  ·  " + modelData.license : ""); color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
                Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: modelData.description; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5 }
            }
            Row {
                id: actions
                anchors.right: parent.right; anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                Text { visible: !modelData.available; anchors.verticalCenter: parent.verticalCenter; text: "Not for this system"; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
                HButton { visible: modelData.hasPage; flat: modelData.installable; text: modelData.installable ? "Page" : "Get it…"; onClicked: Community.openPage(modelData.id) }
                HButton { visible: modelData.installed; flat: true; text: "Remove"; onClicked: Community.uninstall(modelData.id) }
                HButton {
                    visible: modelData.installable && modelData.available && (!modelData.installed || modelData.update)
                    primary: true
                    enabled: modelData.progress < 0
                    text: modelData.progress >= 0 ? Math.round(modelData.progress * 100) + " %" : modelData.update ? "Update" : "Install"
                    onClicked: Community.install(modelData.id)
                }
            }
        }
        Text {
            anchors.centerIn: parent
            visible: cards.count === 0
            text: Community.loading ? "Loading…" : page.kind === "installed" ? "Nothing installed from the community yet." : "Nothing found."
            color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize
        }
    }
}
