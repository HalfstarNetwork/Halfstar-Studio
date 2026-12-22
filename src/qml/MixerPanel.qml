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
                    Row {
                        id: stripsRow
                        height: stripsView.height
                        spacing: 1
                        // Where a dragged strip would go: before strips.itemAt(gap)
                        property int gap: -1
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
                                onReorderMoved: (sceneX) => stripsRow.showGap(stripsRow.mapFromItem(null, sceneX, 0).x)
                                onReorderDropped: stripsRow.drop(model.trackId)
                                onClicked: tracks.select(trackId)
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
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: tracks.showAddMenu() }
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
            Layout.preferredWidth: 400
            StudioDropArea {
                anchors.fill: parent
                instruments: false
                Rectangle { anchors.fill: parent; visible: parent.containsDrag; color: "transparent"; border.width: 2; border.color: Theme.accent }
                onItemsDropped: (items) => { for (const i of items) Mixer.addEffectItem(i) }
            }
        }
    }
}
