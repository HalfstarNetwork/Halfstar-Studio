// Browser: sounds and instruments by style (click: listen, double-click: new track, drag onto a track), VST3 plugins
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    signal closeRequested()
    color: Theme.panel
    property int page: 0
    onPageChanged: if (page === 2) Qt.callLater(browser.ensureScanned)

    BrowserModel { id: browser }
    Connections { target: Params; function onPresetsChanged() { browser.reloadInstruments() } }
    // Ctrl+F from anywhere in the window
    function focusSearch() { searchField.forceActiveFocus(); searchField.selectAll() }

    // Small star shown at the right of a row
    component Star: T.AbstractButton {
        id: star
        property bool on: false
        property bool rowHovered: false
        width: 24; height: 24
        visible: on || rowHovered
        contentItem: Item { Icon { anchors.centerIn: parent; name: "star"; size: 13; color: star.on ? Theme.accent : Theme.textDim; opacity: star.on || star.hovered ? 1 : 0.6 } }
        background: Item {}
    }
    component StyleDelegate: T.ItemDelegate {
        id: sd
        required property var modelData
        required property int index
        property int highlightedRow: -1
        width: ListView.view ? ListView.view.width : 0
        enabled: !modelData.header
        height: modelData.header ? 26 : 28
        highlighted: highlightedRow === index
        contentItem: Text {
            text: sd.modelData.header ? sd.modelData.name.toUpperCase() : sd.modelData.name
            color: sd.modelData.header ? Theme.textDim : sd.highlighted ? "#ffffff" : Theme.text
            font.family: Theme.fontFamily
            font.pointSize: sd.modelData.header ? Theme.fontSize - 1.5 : Theme.fontSize
            font.weight: sd.modelData.header ? Font.DemiBold : Font.Normal
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
            leftPadding: sd.modelData.header ? 4 : 10
        }
        background: Rectangle { radius: 5; color: sd.highlighted ? Theme.accent : "transparent" }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Header: Sounds / Instruments / Plugins segmented control and close
        Item {
            Layout.fillWidth: true
            implicitHeight: 44
            Rectangle {
                id: seg
                anchors.left: parent.left
                anchors.leftMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(236, panel.width - 50); height: 28; radius: 8
                color: Theme.dark ? Qt.darker(Theme.window, 1.1) : Qt.darker(Theme.panel, 1.06)
                Row {
                    anchors.fill: parent
                    anchors.margins: 2
                    Repeater {
                        model: ["Sounds", "Instruments", "Plugins"]
                        delegate: Rectangle {
                            width: (seg.width - 4) * [0.29, 0.42, 0.29][index]; height: seg.height - 4; radius: 6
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

        HTextField {
            id: searchField
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            Layout.bottomMargin: 6
            leftPadding: 30
            placeholderText: ["Search sounds…", "Search instruments…", "Search plugins…"][panel.page]
            onTextChanged: searchDelay.restart()
            Keys.onEscapePressed: { text = ""; tree.forceActiveFocus() }
            Keys.onDownPressed: panel.page === 0 ? tree.focusFirst() : panel.page === 1 ? presets.focusFirst() : undefined
            Icon { x: 9; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 13; color: Theme.textDim }
            HIconButton {
                anchors.right: parent.right; anchors.rightMargin: 2; anchors.verticalCenter: parent.verticalCenter
                implicitWidth: 24; implicitHeight: 24
                visible: searchField.text !== ""
                iconName: "win-close"; iconSize: 10; tip: "Clear"
                onClicked: searchField.text = ""
            }
            Timer { id: searchDelay; interval: 120; onTriggered: browser.search = searchField.text }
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
                delegate: StyleDelegate { highlightedRow: places.highlightedIndex }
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
                // Arrow keys: next sound, heard at once; Enter: new track
                function focusFirst() { forceActiveFocus(); if (count > 0) { currentIndex = 0; browser.activate(0) } }
                function step(d) {
                    const i = Math.max(0, Math.min(count - 1, currentIndex + d))
                    if (i === currentIndex) return
                    currentIndex = i
                    if (!browser.data(browser.index(i, 0), 260)) browser.activate(i)
                }
                Keys.onDownPressed: step(1)
                Keys.onUpPressed: step(-1)
                Keys.onRightPressed: if (currentIndex >= 0 && browser.data(browser.index(currentIndex, 0), 260)) browser.toggle(currentIndex)
                Keys.onLeftPressed: if (currentIndex >= 0 && browser.data(browser.index(currentIndex, 0), 260)) browser.toggle(currentIndex)
                Keys.onReturnPressed: if (currentIndex >= 0) browser.addToProject(currentIndex)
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
                            width: Math.min(implicitWidth, row.width - (model.isDir ? 90 : 66) - model.depth * 14)
                            text: model.name
                            elide: Text.ElideRight
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pointSize: Theme.fontSize
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            readonly property real room: row.width - x - parent.x - 30
                            visible: model.detail !== "" && room > 24
                            width: room
                            text: model.detail
                            elide: Text.ElideRight
                            color: Theme.textDim
                            font.family: Theme.fontFamily
                            font.pointSize: Theme.fontSize - 1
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
                        onClicked: { tree.forceActiveFocus(); tree.currentIndex = index; browser.activate(index) }
                        onDoubleClicked: browser.addToProject(index)
                    }
                    Star {
                        anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                        visible: !model.isDir && (on || rowHovered)
                        on: model.favorite; rowHovered: hover.hovered
                        onClicked: browser.toggleFavorite(index)
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: tree.count === 0
                    width: tree.width - 40
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: browser.search !== "" ? "No sound matches “" + browser.search + "”." : "Nothing here yet."
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize
                }
            }
            Text {
                Layout.fillWidth: true
                Layout.margins: 10
                wrapMode: Text.WordWrap
                text: "Click or ↑ ↓: listen · Double-click: new track · Drag onto a track to use it there"
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize - 1
            }
        }

        // ---- Instruments: presets of every plugin, by style and by role ----
        ColumnLayout {
            visible: panel.page === 1
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 6
            HComboBox {
                id: styleBox
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.rightMargin: 10
                readonly property var entries: [{ name: "All styles", key: "", header: false }, { name: "★  Favourites", key: "favorites:", header: false }, { name: "Styles", key: "-", header: true }]
                    .concat(browser.styles.map(s => ({ name: s, key: s, header: false })))
                model: entries
                textRole: "name"
                currentIndex: Math.max(0, entries.findIndex(e => e.key === browser.instrumentStyle))
                onActivated: (i) => { if (!entries[i].header) browser.instrumentStyle = entries[i].key }
                delegate: StyleDelegate { highlightedRow: styleBox.highlightedIndex }
            }
            ListView {
                id: presets
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: browser.instruments
                boundsBehavior: Flickable.StopAtBounds
                currentIndex: -1
                T.ScrollBar.vertical: T.ScrollBar {}
                function listen(i) { const p = browser.instruments[i]; if (p) browser.previewInstrument(p.kind, p.name) }
                function focusFirst() { forceActiveFocus(); if (count > 0) { currentIndex = 0; listen(0) } }
                Keys.onDownPressed: if (currentIndex < count - 1) { currentIndex++; listen(currentIndex) }
                Keys.onUpPressed: if (currentIndex > 0) { currentIndex--; listen(currentIndex) }
                Keys.onReturnPressed: { const p = browser.instruments[currentIndex]; if (p) browser.addInstrument(p.kind, p.name) }
                section.property: "type"
                section.delegate: Text {
                    required property string section
                    width: presets.width
                    leftPadding: 12; topPadding: 10; bottomPadding: 4
                    text: section.toUpperCase()
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize - 1.5
                    font.weight: Font.DemiBold
                }
                delegate: Rectangle {
                    id: pr
                    required property var modelData
                    required property int index
                    width: presets.width
                    height: 28
                    color: presets.currentIndex === index ? Theme.selection : prHover.hovered ? Theme.hover : "transparent"
                    HoverHandler { id: prHover }
                    Row {
                        x: 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 7
                        Icon { anchors.verticalCenter: parent.verticalCenter; name: "piano"; size: 13; color: Theme.textDim }
                        Text { id: prName; anchors.verticalCenter: parent.verticalCenter; text: pr.modelData.name; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.max(0, pr.width - x - 46)
                            text: pr.modelData.kind
                            elide: Text.ElideRight
                            color: Theme.textDim
                            font.family: Theme.fontFamily
                            font.pointSize: Theme.fontSize - 1
                        }
                    }
                    Item {
                        id: prDrag
                        Drag.active: prArea.drag.active
                        Drag.dragType: Drag.Automatic
                        Drag.supportedActions: Qt.CopyAction
                        Drag.mimeData: ({ "application/x-halfstar-instrument": "preset:" + pr.modelData.kind + "|" + pr.modelData.name })
                        Drag.keys: ["application/x-halfstar-instrument"]
                    }
                    MouseArea {
                        id: prArea
                        anchors.fill: parent
                        drag.target: prDrag
                        onClicked: { presets.forceActiveFocus(); presets.currentIndex = pr.index; presets.listen(pr.index) }
                        onDoubleClicked: browser.addInstrument(pr.modelData.kind, pr.modelData.name)
                    }
                    Star {
                        anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                        on: pr.modelData.favorite; rowHovered: prHover.hovered
                        onClicked: browser.toggleInstrumentFavorite(pr.modelData.kind, pr.modelData.name)
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: presets.count === 0
                    width: presets.width - 40
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: "No instrument here. Try another style or search."
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize
                }
            }
            Text {
                Layout.fillWidth: true
                Layout.margins: 10
                wrapMode: Text.WordWrap
                text: "Click or ↑ ↓: listen · Double-click: new track · Drag onto a track to replace its instrument"
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize - 1
            }
        }

        // ---- Plugins ----
        ColumnLayout {
            visible: panel.page === 2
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
