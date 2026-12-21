// Plugin manager: instruments, effects, tools and content, each can be turned off
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

T.Popup {
    id: dlg
    property string category: "All plugins"
    property var list: []
    function reload() { list = Plugins.plugins(category, search.text) }
    anchors.centerIn: parent
    width: Math.min(920, parent ? parent.width - 80 : 920)
    height: Math.min(640, parent ? parent.height - 80 : 640)
    modal: true
    focus: true
    padding: 0
    closePolicy: T.Popup.CloseOnEscape
    background: MenuSurface {}
    onAboutToShow: reload()
    function showCommunity() { category = "Community"; open() }
    onCategoryChanged: reload()

    contentItem: ColumnLayout {
        MiddleClose { onClosed: dlg.close() }
        spacing: 0
        // Restart banner
        Rectangle {
            visible: Plugins.restartRequired
            Layout.fillWidth: true
            implicitHeight: 46
            radius: 10
            color: Theme.accentSoft
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 10
                Text { Layout.fillWidth: true; text: "Restart Halfstar Studio to apply your plugin changes."; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                HButton { primary: true; text: "Restart now"; onClicked: Plugins.restart() }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 16
            spacing: 14
            // Categories
            Column {
                Layout.preferredWidth: 180
                Layout.fillHeight: true
                spacing: 2
                Text { leftPadding: 10; bottomPadding: 8; text: "Plugins"; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 4; font.weight: Font.DemiBold }
                Repeater {
                    model: Plugins.categories
                    delegate: Rectangle {
                        width: 180; height: 30; radius: 7
                        color: dlg.category === modelData ? Theme.accent : (catHover.hovered ? Theme.hover : "transparent")
                        HoverHandler { id: catHover }
                        Text { anchors.verticalCenter: parent.verticalCenter; x: 10; text: modelData; color: dlg.category === modelData ? "#ffffff" : Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                        MouseArea { anchors.fill: parent; onClicked: dlg.category = modelData }
                    }
                }
                Item { width: 1; height: 10 }
                Rectangle {
                    width: 180; height: 34; radius: 7
                    color: dlg.category === "Community" ? Theme.accent : (comHover.hovered ? Theme.hover : Theme.control)
                    HoverHandler { id: comHover }
                    Row {
                        x: 10; spacing: 8; anchors.verticalCenter: parent.verticalCenter
                        Icon { name: "community"; size: 16; color: dlg.category === "Community" ? "#ffffff" : Theme.accent }
                        Text { text: "Community"; color: dlg.category === "Community" ? "#ffffff" : Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
                    }
                    MouseArea { anchors.fill: parent; onClicked: dlg.category = "Community" }
                }
            }
            CommunityPage { visible: dlg.category === "Community"; Layout.fillWidth: true; Layout.fillHeight: true }
            ColumnLayout {
                visible: dlg.category !== "Community"
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 10
                RowLayout {
                    HTextField { id: search; Layout.fillWidth: true; placeholderText: "Search plugins"; onTextChanged: dlg.reload() }
                    HButton { iconName: "folder"; text: "Your plugins folder"; onClicked: Plugins.openUserFolder() }
                }
                HListView {
                    id: cards
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 8
                    model: dlg.list
                    delegate: Rectangle {
                        width: cards.width - 10
                        implicitHeight: cardRow.implicitHeight + 24
                        radius: 10
                        color: Theme.panelAlt
                        border.width: 1
                        border.color: Theme.border
                        RowLayout {
                            id: cardRow
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 14
                            Rectangle {
                                Layout.alignment: Qt.AlignTop
                                implicitWidth: 44; implicitHeight: 44; radius: 9
                                color: modelData.tintSoft
                                Text { anchors.centerIn: parent; text: modelData.initial; color: modelData.tint; font.family: Theme.fontFamily; font.pointSize: 14; font.weight: Font.DemiBold }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 3
                                RowLayout {
                                    spacing: 8
                                    Text { text: modelData.title; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 1; font.weight: Font.DemiBold }
                                    Text { text: modelData.meta; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
                                }
                                Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: modelData.description; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                                Text { visible: modelData.extra !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: modelData.extra; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
                            }
                            ColumnLayout {
                                Layout.alignment: Qt.AlignTop
                                HCheckBox { text: "Enabled"; tip: "Used from the next start of Halfstar Studio"; checked: modelData.enabled; onToggled: Plugins.setEnabled(modelData.name, checked) }
                                HButton { visible: modelData.hasOptions; text: "Options…"; onClicked: Plugins.optionsRequested(modelData.name) }
                                HButton { flat: true; text: "Show files"; tip: "Opens the folder of this plugin"; onClicked: Plugins.openFolder(modelData.dir) }
                            }
                        }
                    }
                    Text {
                        anchors.centerIn: parent
                        width: parent.width - 40
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        visible: cards.count === 0
                        text: dlg.category === "Installed by you" ? "No plugin installed yet. Put sound libraries or preset banks in your plugins folder." : "No plugin found."
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pointSize: Theme.fontSize
                    }
                }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 12
            Layout.leftMargin: 16
            Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: "Built-in instruments and effects are standard VST3 plugins: you can also use them in other music software."; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
            HButton { primary: true; text: "Done"; onClicked: dlg.close() }
        }
    }
}
