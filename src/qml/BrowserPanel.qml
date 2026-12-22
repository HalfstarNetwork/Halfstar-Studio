// Browser: sounds and instruments by style (click: listen, double-click: new track, drag onto a track), plugins
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    signal closeRequested()
    color: Theme.panel
    property int page: 0

    BrowserModel { id: browser }
    Connections { target: browser; function onFilterChanged() { tree.currentIndex = -1; tree.positionViewAtBeginning() } }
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
        Tip { text: star.on ? "Remove from the favourites" : "Add to the favourites"; on: star.hovered }
    }
    component StyleDelegate: T.ItemDelegate {
        id: sd
        required property var modelData
        required property int index
        property int highlightedRow: -1
        signal removed()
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
        HIconButton {
            visible: sd.modelData.removable === true
            anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter
            implicitWidth: 22; implicitHeight: 22
            iconName: "win-close"; iconSize: 9; tip: "Remove this folder from the list\nThe files stay on the computer"
            onClicked: sd.removed()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Header: Sounds / Instruments / Plugins segmented control and close
        Item {
            Layout.fillWidth: true
            implicitHeight: 44
            MiddleClose { onClosed: panel.closeRequested() }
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
                            MouseArea { id: pageArea; anchors.fill: parent; hoverEnabled: true; onClicked: panel.page = index }
                            Tip { on: pageArea.containsMouse; text: ["Sounds\nDrums, loops and samples, by style", "Instruments\nPresets of every instrument: bass, keys, pads, leads…", "Plugins\nInstruments and effects, Halfstar’s and yours"][index] }
                        }
                    }
                }
            }
            HIconButton {
                anchors.right: parent.right
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                iconName: "win-close"; iconSize: 12; tip: "Hide the Browser\nBack with Window › Browser"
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
                delegate: StyleDelegate {
                    highlightedRow: places.highlightedIndex
                    onRemoved: { const list = browser, row = index; places.popup.close(); list.removeFolder(row) }   // this row goes with the popup
                }
            }
            // What to show: loops or single hits, in the key of the project
            RowLayout {
                visible: browser.similarTo === ""
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.rightMargin: 10
                spacing: 4
                Repeater {
                    model: [["Loops", "Only loops"], ["One-shots", "Only single sounds: drums, notes, effects"]]
                    FilterChip { text: modelData[0]; tip: modelData[1]; checked: browser.kind === index + 1; onClicked: browser.kind = checked ? 0 : index + 1 }
                }
                FilterChip {
                    text: "In key"
                    enabled: browser.projectKey !== ""
                    opacity: enabled ? 1 : 0.45
                    checked: browser.inKey
                    tip: "Only sounds whose notes go with " + browser.projectKey
                    onClicked: browser.inKey = !checked
                    HoverHandler { id: keyHover; enabled: true }
                    Tip { on: keyHover.hovered && browser.projectKey === ""; text: "In key\nChoose the scale of the project in the Piano roll first" }
                }
                Item { Layout.fillWidth: true }
            }
            RowLayout {
                visible: browser.similarTo !== ""
                Layout.fillWidth: true
                Layout.leftMargin: 12
                Layout.rightMargin: 10
                Text {
                    Layout.fillWidth: true
                    text: "Sounds like “" + browser.similarTo + "”"
                    elide: Text.ElideRight
                    color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold
                }
                HIconButton { implicitWidth: 24; implicitHeight: 24; iconName: "win-close"; iconSize: 10; tip: "Back to the list"; onClicked: browser.closeSimilar() }
            }
            HListView {
                id: tree
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: browser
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
                Keys.onEscapePressed: browser.stop()
                HMenu {
                    id: soundMenu
                    property int row: -1
                    property bool favorite: false
                    HMenuItem { text: "Find similar sounds"; onTriggered: browser.findSimilar(soundMenu.row) }
                    HMenuSeparator {}
                    HMenuItem { text: "Use on the selected track"; onTriggered: browser.useOnTrack(soundMenu.row) }
                    HMenuItem { text: "Add as a new track"; onTriggered: browser.addToProject(soundMenu.row) }
                    HMenuSeparator {}
                    HMenuItem { text: soundMenu.favorite ? "Remove from the favourites" : "Add to the favourites"; onTriggered: browser.toggleFavorite(soundMenu.row) }
                    HMenuItem { text: "Show in its folder"; onTriggered: browser.showInFolder(soundMenu.row) }
                }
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
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: (m) => {
                            if (m.button === Qt.RightButton) {
                                if (model.isDir) return
                                tree.currentIndex = index
                                soundMenu.row = index
                                soundMenu.favorite = model.favorite
                                soundMenu.popup()
                                return
                            }
                            tree.forceActiveFocus(); tree.currentIndex = index; browser.activate(index)
                        }
                        onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) browser.addToProject(index) }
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
                    text: browser.pending > 0 && (browser.similarTo !== "" || browser.kind || browser.inKey) ? "Listening to your sounds…\n" + browser.pending + " to go"
                        : browser.search !== "" ? "No sound matches “" + browser.search + "”." : browser.kind || browser.inKey ? "No such sound here." : "Nothing here yet."
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize
                }
            }
            Text {
                visible: browser.more
                Layout.fillWidth: true
                Layout.leftMargin: 12
                Layout.rightMargin: 10
                wrapMode: Text.WordWrap
                text: "There are more: add a word to the search."
                color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.rightMargin: 10
                spacing: 8
                HCheckBox {
                    text: "Match the project"
                    tip: "Match the project\nLoops are heard at the tempo and in the key of the project, and in time with the song while it plays"
                    checked: browser.match
                    onToggled: browser.match = checked
                }
                Item { Layout.fillWidth: true }
                HSlider {
                    Layout.preferredWidth: 70
                    from: 0; to: 1; value: browser.volume
                    tip: "Volume of the sounds of the Browser: " + Math.round(value * 100) + " %"
                    onMoved: browser.volume = value
                }
            }
            Text {
                Layout.fillWidth: true
                Layout.margins: 10
                Layout.topMargin: 0
                wrapMode: Text.WordWrap
                text: "Click or ↑ ↓: listen · Double-click: new track · Right-click: similar sounds · Drag onto a track to use it there"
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
            HListView {
                id: presets
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: browser.instruments
                currentIndex: -1
                function listen(i) { const p = browser.instruments[i]; if (p && p.file) browser.previewFile(p.file); else if (p) browser.previewInstrument(p.kind, p.name) }
                function add(p) { if (p && p.file) browser.addFile(p.file, false); else if (p) browser.addInstrument(p.kind, p.name) }
                function focusFirst() { forceActiveFocus(); if (count > 0) { currentIndex = 0; listen(0) } }
                Keys.onDownPressed: if (currentIndex < count - 1) { currentIndex++; listen(currentIndex) }
                Keys.onUpPressed: if (currentIndex > 0) { currentIndex--; listen(currentIndex) }
                Keys.onReturnPressed: add(browser.instruments[currentIndex])
                Keys.onEscapePressed: browser.stop()
                HMenu {
                    id: ownMenu
                    property var preset: ({})
                    HMenuItem { text: "Use on the selected track"; onTriggered: browser.addFile(ownMenu.preset.file, true) }
                    HMenuItem { text: "Add as a new track"; onTriggered: browser.addFile(ownMenu.preset.file, false) }
                    HMenuSeparator {}
                    HMenuItem { text: "Show in its folder"; onTriggered: browser.showFile(ownMenu.preset.file) }
                    HMenuItem { text: "Delete…"; onTriggered: browser.deleteOwnInstrument(ownMenu.preset.file) }
                }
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
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 20; height: 20; radius: 4
                            color: pr.modelData.color
                            Icon { anchors.centerIn: parent; name: pr.modelData.icon; size: 14; color: "#ffffff" }
                        }
                        Text { id: prName; anchors.verticalCenter: parent.verticalCenter; text: pr.modelData.name; width: Math.min(implicitWidth, pr.width - 74); elide: Text.ElideRight; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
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
                        Drag.mimeData: pr.modelData.file ? ({ "text/uri-list": pr.modelData.url }) : ({ "application/x-halfstar-instrument": "preset:" + pr.modelData.kind + "|" + pr.modelData.name })
                        Drag.keys: [pr.modelData.file ? "text/uri-list" : "application/x-halfstar-instrument"]
                    }
                    MouseArea {
                        id: prArea
                        anchors.fill: parent
                        drag.target: prDrag
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: (m) => {
                            presets.forceActiveFocus(); presets.currentIndex = pr.index
                            if (m.button === Qt.LeftButton) presets.listen(pr.index)
                            else if (pr.modelData.file) { ownMenu.preset = pr.modelData; ownMenu.popup() }
                        }
                        onDoubleClicked: (m) => { if (m.button === Qt.LeftButton) presets.add(pr.modelData) }
                    }
                    Star {
                        anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                        on: pr.modelData.favorite; rowHovered: prHover.hovered
                        onClicked: pr.modelData.file ? browser.toggleFileFavorite(pr.modelData.file) : browser.toggleInstrumentFavorite(pr.modelData.kind, pr.modelData.name)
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
        BrowserPlugins {
            visible: panel.page === 2
            Layout.fillWidth: true
            Layout.fillHeight: true
            search: browser.search
        }
    }
}
