// Meters: the sound of a track or of the master
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core
import Halfstar.Meters

Rectangle {
    id: panel
    color: Theme.panel
    onVisibleChanged: Meters.on = visible
    Component.onCompleted: Meters.on = visible
    Component.onDestruction: Meters.on = false

    component Title: Text {
        property string more: ""
        text: more === "" ? title : title + "  ·  " + more
        property string title
        color: Theme.textDim
        elide: Text.ElideRight
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 0.5
        font.weight: Font.Medium
    }
    component Screen: Rectangle {
        default property alias content: inside.data
        radius: 8
        color: Theme.field
        border.width: 1
        border.color: Theme.border
        Item { id: inside; anchors.fill: parent; anchors.margins: 3; clip: true }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Toolbar {
            Layout.fillWidth: true
            ToolLabel { text: "Look at" }
            HComboBox {
                implicitWidth: 190
                model: Meters.sources
                textRole: "name"
                currentIndex: Meters.source
                onModelChanged: currentIndex = Qt.binding(() => Meters.source)
                onActivated: (i) => Meters.source = i
                tip: "Look at\nThe master is the whole song. Selected track follows the track you work on"
            }
            ToolLabel { text: "Compare with" }
            HComboBox {
                implicitWidth: 170
                model: [{ name: "Nothing" }].concat(Meters.sources.slice(1))
                textRole: "name"
                currentIndex: Meters.other
                onModelChanged: currentIndex = Qt.binding(() => Meters.other)
                onActivated: (i) => Meters.other = i
                tip: "Compare with\nDraws the wave of another track behind: a kick and its 808 should not push at the same time"
            }
            Item { Layout.fillWidth: true }
            HButton { text: Meters.paused ? "Paused" : "Pause"; checkable: true; checked: Meters.paused; onClicked: Meters.paused = !Meters.paused; tip: "Pause\nKeeps the pictures as they are, to look at them. The song goes on" }
        }

        GridLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 12
            columns: 2
            columnSpacing: 12
            rowSpacing: 6

            Title { Layout.fillWidth: false; title: "Stereo" }
            RowLayout {
                spacing: 8
                Title { Layout.fillWidth: true; title: "Wave"; more: Meters.name }
                HComboBox {
                    implicitWidth: 100
                    model: wave.spans
                    currentIndex: wave.span
                    onActivated: (i) => wave.span = i
                    tip: "Length\nHow much of the song is shown. Each time round, it is drawn at the same place"
                }
            }

            ColumnLayout {
                Layout.rowSpan: 3
                Layout.fillWidth: false
                Layout.preferredWidth: Math.min(panel.width * 0.38, panel.height * 0.72)
                Layout.fillHeight: true
                spacing: 8
                Screen {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    StereoMeter { id: stereo; anchors.fill: parent }
                }
                // -1 to 1, the good side on the right
                Item {
                    Layout.fillWidth: true
                    implicitHeight: 40
                    Rectangle {
                        id: scale
                        width: parent.width
                        height: 8
                        radius: 4
                        color: Theme.field
                        border.width: 1
                        border.color: Theme.border
                        Rectangle { x: parent.width / 2; width: 1; height: parent.height; color: Theme.textDim; opacity: 0.5 }
                        Rectangle {
                            visible: !stereo.silent
                            width: 12; height: 12; radius: 6
                            anchors.verticalCenter: parent.verticalCenter
                            x: (stereo.correlation + 1) / 2 * (parent.width - width)
                            color: stereo.correlation < -0.1 ? "#e5484d" : stereo.correlation < 0.2 ? "#e0a030" : "#46a758"
                        }
                    }
                    Text { anchors.left: parent.left; anchors.bottom: parent.bottom; text: "Cancels"; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
                    Text { anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; text: "Wide"; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
                    Text { anchors.right: parent.right; anchors.bottom: parent.bottom; text: "Mono"; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
                }
                Text {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    wrapMode: Text.WordWrap
                    color: stereo.correlation < -0.1 && !stereo.silent ? "#e5484d" : Theme.textDim
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize - 0.5
                    text: stereo.silent ? "Play something to see it."
                        : stereo.correlation < -0.1 ? "The two sides cancel each other: a part of this will vanish on a phone or in a club."
                        : Math.abs(stereo.balance) > 0.25 ? "It leans to the " + (stereo.balance < 0 ? "left." : "right.")
                        : stereo.correlation < 0.2 ? "Very wide. Listen to it in mono, to be sure that nothing important is lost."
                        : stereo.correlation > 0.98 ? "In the middle, as in mono." : "Wide, and safe in mono."
                }
            }
            Screen {
                Layout.fillWidth: true
                Layout.fillHeight: true
                WaveMeter { id: wave; anchors.fill: parent }
            }
            Title { title: "Last seconds"; more: gram.under }
            Screen {
                Layout.fillWidth: true
                Layout.fillHeight: true
                SpectrogramMeter { id: gram; anchors.fill: parent }
            }
        }
    }
}
