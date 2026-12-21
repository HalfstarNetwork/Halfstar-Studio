// Mixer: one console strip per track and the master; effects and routing of the selected track on the right
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    color: Theme.panel

    TrackList { id: tracks; includeMaster: true }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ---- Strips ----
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Theme.dark ? Qt.darker(Theme.window, 1.12) : Qt.darker(Theme.panel, 1.08)
            Flickable {
                id: stripsView
                anchors.fill: parent
                contentWidth: stripsRow.width
                contentHeight: height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.HorizontalFlick
                T.ScrollBar.horizontal: T.ScrollBar { policy: T.ScrollBar.AsNeeded }
                Row {
                    id: stripsRow
                    height: stripsView.height
                    spacing: 1
                    Repeater {
                        model: tracks
                        delegate: MixerStrip {
                            height: stripsRow.height
                            onMenuRequested: tracks.showMenu(trackId)
                            onClicked: tracks.select(trackId)
                            onMuteToggled: (on) => tracks.setMuted(trackId, on)
                            onSoloToggled: (on) => tracks.setSolo(trackId, on)
                        }
                    }
                }
            }
        }
        Rectangle { Layout.fillHeight: true; Layout.preferredWidth: 1; color: Theme.border }

        // ---- Effects and routing ----
        EffectsPanel {
            Layout.fillHeight: true
            Layout.preferredWidth: 400
        }
    }
}
