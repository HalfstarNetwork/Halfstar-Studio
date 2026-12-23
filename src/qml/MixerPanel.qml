// Mixer: one console strip per track and the master; effects and routing of the selected track on the right
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    color: Theme.panel

    TrackList { id: tracks; includeMaster: true; foldGroups: true }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ---- Strips ----
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            MixesBar { Layout.fillWidth: true }
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.dark ? Qt.darker(Theme.window, 1.12) : Qt.darker(Theme.panel, 1.08)
                HFlickable {
                    id: stripsView
                    anchors.fill: parent
                    contentWidth: stripsRow.width
                    contentHeight: height
                    clip: true
                    T.ScrollBar.horizontal: HScrollBar {}
                    // A track that is chosen in another tab comes into sight
                    property int shown: -1      // looked at once: scrolling away from it is allowed
                    function showChosen() {
                        for (let i = 0; i < strips.count; ++i) {
                            const s = strips.itemAt(i)
                            if (!s || !s.chosen || s.stripMaster) continue
                            if (s.stripTrack === shown || width <= 0 || (i > 0 && s.x === 0)) return     // not laid out yet
                            shown = s.stripTrack
                            if (s.x + s.width <= contentX || s.x >= contentX + width - 84)
                                contentX = Math.max(0, Math.min(contentWidth - width, s.x + s.width / 2 - (width - 84) / 2))
                        }
                    }
                    onWidthChanged: Qt.callLater(showChosen)
                    onContentWidthChanged: Qt.callLater(showChosen)
                    // A strip that is dragged to an edge makes the others scroll
                    Timer {
                        running: stripsRow.edge !== 0
                        repeat: true; interval: 25
                        onTriggered: {
                            stripsView.contentX = Math.max(0, Math.min(stripsView.contentWidth - stripsView.width, stripsView.contentX + 12 * stripsRow.edge))
                            stripsRow.showGap(stripsView.contentX + stripsRow.dragX)
                        }
                    }
                    Row {
                        id: stripsRow
                        height: stripsView.height
                        spacing: 1
                        // Where a dragged strip would go: before strips.itemAt(gap)
                        property int gap: -1
                        property int edge: 0
                        property real dragX: 0      // in the view
                        function showGap(x) {
                            let g = 0
                            while (g < strips.count && !strips.itemAt(g).stripMaster && x > strips.itemAt(g).x + strips.itemAt(g).width / 2) ++g
                            gap = g
                        }
                        function drop(trackId) {
                            const at = gap >= 0 && gap < strips.count ? strips.itemAt(gap) : null
                            gap = -1
                            // the model is rebuilt: let the mouse handler finish first
                            const before = at && !at.stripMaster ? at.stripTrack : 0
                            Qt.callLater(() => tracks.move(trackId, before))
                        }
                        Repeater {
                            id: strips
                            model: tracks
                            delegate: MixerStrip {
                                id: strip
                                height: stripsRow.height
                                // The master stays in sight, at the right, while the others scroll under it
                                z: model.isMaster ? 1 : 0
                                transform: Translate { x: strip.stripMaster ? Math.min(0, stripsView.contentX + stripsView.width - strip.width - strip.x) : 0 }
                                Rectangle { visible: strip.stripMaster; x: -1; width: 1; height: parent.height; color: Theme.border }
                                StudioDropArea {
                                    anchors.fill: parent
                                    instruments: model.isInstrument
                                    Rectangle { anchors.fill: parent; visible: parent.containsDrag; color: Theme.accentSoft; opacity: 0.6; border.width: 2; border.color: Theme.accent }
                                    onItemsDropped: (items) => tracks.dropOn(model.trackId, items)
                                }
                                onFoldToggled: tracks.fold(trackId, !model.folded)
                                onMenuRequested: tracks.showMenu(trackId)
                                readonly property int stripTrack: model.trackId
                                readonly property bool stripMaster: model.isMaster
                                onReorderMoved: (sceneX) => {
                                    stripsRow.dragX = stripsView.mapFromItem(null, sceneX, 0).x
                                    stripsRow.edge = stripsRow.dragX < 24 ? -1 : stripsRow.dragX > stripsView.width - 84 ? 1 : 0
                                    stripsRow.showGap(stripsView.contentX + stripsRow.dragX)
                                }
                                onDraggingChanged: if (!dragging) stripsRow.edge = 0
                                readonly property bool chosen: model.current
                                onChosenChanged: Qt.callLater(stripsView.showChosen)
                                onReorderDropped: stripsRow.drop(model.trackId)
                                onClicked: tracks.pick(trackId)
                                onTouched: tracks.select(trackId)
                                onMuteToggled: (on) => tracks.setMuted(trackId, on)
                                onSoloToggled: (on) => tracks.setSolo(trackId, on)
                            }
                        }
                        // add a track (or drop a sound / instrument here for a new one)
                        Rectangle {
                            width: 84
                            height: stripsRow.height
                            color: addHover.hovered || addDrop.containsDrag ? Theme.hover : "transparent"
                            HoverHandler { id: addHover }
                            Tip { text: "Add track\nAn instrument, a sound, an audio track or a bus. You can also drop a sound here"; on: addHover.hovered && !addDrop.containsDrag }
                            Column {
                                anchors.centerIn: parent
                                spacing: 6
                                Rectangle {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 34; height: 34; radius: 17
                                    color: Theme.control
                                    border.width: 1
                                    border.color: Theme.border
                                    Icon { anchors.centerIn: parent; name: "plus"; size: 16; color: Theme.text }
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 76
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.WordWrap
                                    text: addDrop.containsDrag ? "New track" : "Add track"
                                    color: Theme.textDim
                                    font.family: Theme.fontFamily
                                    font.pointSize: Theme.fontSize - 1
                                }
                            }
                            MouseArea { anchors.fill: parent; Component.onCompleted: Pointers.use(this, "pointer"); onClicked: tracks.showAddMenu() }
                            StudioDropArea {
                                id: addDrop
                                anchors.fill: parent
                                effects: false
                                onItemsDropped: (items) => tracks.dropOn(0, items)
                            }
                        }
                    }
                    Rectangle {
                        visible: stripsRow.gap >= 0
                        x: { const s = stripsRow.gap >= 0 ? strips.itemAt(stripsRow.gap) : null; return s ? s.x - 2 : 0 }
                        width: 3
                        height: stripsView.height
                        color: Theme.accent
                    }
                }
            }
        }
        Rectangle { Layout.fillHeight: true; Layout.preferredWidth: 1; color: Theme.border }

        // ---- Effects and routing ----
        EffectsPanel {
            Layout.fillHeight: true
            Layout.preferredWidth: Math.max(320, Math.min(400, panel.width * 0.36))     // the strips need room too
            StudioDropArea {
                anchors.fill: parent
                instruments: false
                Rectangle { anchors.fill: parent; visible: parent.containsDrag; color: "transparent"; border.width: 2; border.color: Theme.accent }
                onItemsDropped: (items) => { for (const i of items) Mixer.addEffectItem(i) }
            }
        }
    }
}
