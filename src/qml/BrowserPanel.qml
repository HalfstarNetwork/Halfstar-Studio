// Browser: sounds (click to preview, double-click to add, drag to the timeline) and VST3 plugins
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    signal closeRequested()
    color: Theme.panel
    property int page: 0
    onPageChanged: if (page === 1) Qt.callLater(browser.ensureScanned)

    BrowserModel { id: browser }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Header: Sounds / Plugins segmented control and close
        Item {
            Layout.fillWidth: true
            implicitHeight: 44
            Rectangle {
                id: seg
                anchors.left: parent.left
                anchors.leftMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                width: 170; height: 28; radius: 8
                color: Theme.dark ? Qt.darker(Theme.window, 1.1) : Qt.darker(Theme.panel, 1.06)
                Row {
                    anchors.fill: parent
                    anchors.margins: 2
                    Repeater {
                        model: ["Sounds", "Plugins"]
                        delegate: Rectangle {
                            width: (seg.width - 4) / 2; height: seg.height - 4; radius: 6
                            color: panel.page === index ? (Theme.dark ? Theme.control : "#ffffff") : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: modelData
                                color: panel.page === index ? Theme.text : Theme.textDim
                                font.family: Theme.fontFamily
                                font.pointSize: Theme.fontSize
                                font.weight: panel.page === index ? Font.DemiBold : Font.Normal
                            }
                            MouseArea { anchors.fill: parent; onClicked: panel.page = index }
                        }
                    }
                }
            }
            HIconButton {
                anchors.right: parent.right
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                iconName: "win-close"; iconSize: 12; tip: "Hide the Browser (Window › Browser)"
                onClicked: panel.closeRequested()
            }
        }

        // ---- Sounds ----
        ColumnLayout {
            visible: panel.page === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 6
            HComboBox {
                id: places
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.rightMargin: 10
                model: browser.places
                textRole: "name"
                currentIndex: browser.placeIndex
                onActivated: (i) => browser.choosePlace(i)
                delegate: T.ItemDelegate {
                    width: ListView.view ? ListView.view.width : 0
                    enabled: !modelData.header
                    height: modelData.header ? 24 : 30
                    contentItem: Text {
                        text: modelData.header ? modelData.name.toUpperCase() : modelData.name
                        color: modelData.header ? Theme.textDim : Theme.text
                        font.family: Theme.fontFamily
                        font.pointSize: modelData.header ? Theme.fontSize - 1.5 : Theme.fontSize
                        font.weight: modelData.header ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: modelData.header ? 4 : 10
                    }
                    background: Rectangle {
                        radius: 5
                        color: parent.highlighted || parent.hovered && !modelData.header ? Theme.accent : "transparent"
                    }
                    highlighted: places.highlightedIndex === index
                }
            }
            ListView {
                id: tree
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: browser
                boundsBehavior: Flickable.StopAtBounds
                T.ScrollBar.vertical: T.ScrollBar {}
                currentIndex: -1
                delegate: Rectangle {
                    id: row
                    width: tree.width
                    height: 26
                    color: tree.currentIndex === index ? Theme.selection : (hover.hovered ? Theme.hover : "transparent")
                    HoverHandler { id: hover }
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        x: 10 + model.depth * 14
                        spacing: 6
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: model.isDir ? "right" : "wave"
                            size: model.isDir ? 10 : 13
                            color: Theme.textDim
                            rotation: model.isDir && model.expanded ? 90 : 0
                            width: 13
                        }
                        Icon { visible: model.isDir; anchors.verticalCenter: parent.verticalCenter; name: "folder"; size: 14; color: Theme.accent }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: row.width - 60 - model.depth * 14
                            text: model.name
                            elide: Text.ElideRight
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pointSize: Theme.fontSize
                        }
                    }
                    // Drag a sound onto the Arrangement or the Sequencer
                    Item {
                        id: dragProxy
                        Drag.active: dragArea.drag.active
                        Drag.dragType: Drag.Automatic
                        Drag.supportedActions: Qt.CopyAction
                        Drag.mimeData: ({ "text/uri-list": model.url })
                        Drag.keys: ["text/uri-list"]
                    }
                    MouseArea {
                        id: dragArea
                        anchors.fill: parent
                        drag.target: model.isDir ? null : dragProxy
                        onClicked: { tree.currentIndex = index; browser.activate(index) }
                        onDoubleClicked: browser.addToProject(index)
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: tree.count === 0
                    text: "No sounds in this folder."
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize
                }
            }
            Text {
                Layout.fillWidth: true
                Layout.margins: 10
                wrapMode: Text.WordWrap
                text: "Click: preview · Double-click: new track · Drag onto a track to use it there, or under the tracks for a new one"
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize - 1
            }
        }

        // ---- Plugins ----
        ColumnLayout {
            visible: panel.page === 1
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 6
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.rightMargin: 10
                HButton { Layout.fillWidth: true; text: browser.scanned ? "Scan again" : "Scan VST3 plugins"; onClicked: browser.scanPlugins() }
                HButton { iconName: "folder"; text: "Add a folder…"; onClicked: browser.addFolder() }
            }
            ListView {
                id: plugList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: browser.plugins
                T.ScrollBar.vertical: T.ScrollBar {}
                // shown under the list (never on top of it) when nothing else was found
                footer: Text {
                    readonly property bool shown: browser.scanned && !browser.plugins.some(p => p.group !== "Included with Halfstar Studio")
                    width: plugList.width
                    height: shown ? implicitHeight : 0
                    visible: shown
                    padding: 14
                    topPadding: 18
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: "No other VST3 plugin found on this computer. If yours are in another folder, use “Add a folder…”."
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize - 0.5
                }
                section.property: "group"
                section.delegate: Text {
                    required property string section
                    width: plugList.width
                    leftPadding: 12; topPadding: 10; bottomPadding: 4
                    text: section.toUpperCase()
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize - 1.5
                    font.weight: Font.DemiBold
                }
                delegate: Rectangle {
                    width: plugList.width
                    height: 40
                    color: ph.hovered ? Theme.hover : "transparent"
                    HoverHandler { id: ph }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        x: 12
                        Text { text: modelData.name; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                        Text { text: (modelData.instrument ? "Instrument" : "Effect") + " · " + modelData.vendor; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
                    }
                    // drag an instrument onto a track (replaces its instrument) or under the tracks (new track)
                    Item {
                        id: plugDrag
                        Drag.active: plugArea.drag.active
                        Drag.dragType: Drag.Automatic
                        Drag.supportedActions: Qt.CopyAction
                        Drag.mimeData: ({ "application/x-halfstar-instrument": modelData.native ? "native:" + modelData.native : "vst3:" + modelData.path + "|" + modelData.name })
                        Drag.keys: ["application/x-halfstar-instrument"]
                    }
                    MouseArea {
                        id: plugArea
                        anchors.fill: parent
                        drag.target: modelData.instrument ? plugDrag : null
                        onDoubleClicked: browser.addPlugin(index)
                    }
                    T.ToolTip.visible: ph.hovered
                    T.ToolTip.delay: 700
                    T.ToolTip.text: modelData.instrument ? "Double-click for a new track, or drag it onto a track to replace its instrument" : "Effects are added from the Mixer (+ Effect)"
                }
            }
            Text {
                Layout.fillWidth: true
                Layout.margins: 10
                wrapMode: Text.WordWrap
                text: browser.pluginInfo
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize - 1
            }
        }
    }
}
