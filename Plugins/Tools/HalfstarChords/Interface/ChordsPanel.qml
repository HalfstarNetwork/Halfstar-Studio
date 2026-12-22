// The Chords tab: the chords of the section above, those to choose from below
import QtQuick
import QtQml
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core
import Halfstar.Chords

Rectangle {
    id: panel
    color: Theme.panel
    readonly property bool roomy: width > 1150
    onVisibleChanged: if (visible) forceActiveFocus()

    Keys.onPressed: (e) => {
        if (e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) return
        if (e.key >= Qt.Key_1 && e.key <= Qt.Key_7) Chords.choose(e.key - Qt.Key_1)
        else if (e.key === Qt.Key_Left) Chords.step(-1)
        else if (e.key === Qt.Key_Right) Chords.step(1)
        else if (e.key === Qt.Key_Delete || e.key === Qt.Key_Backspace) Chords.clear()
        else return
        e.accepted = true
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Toolbar {
            Layout.fillWidth: true
            Text { visible: Chords.ready; text: Chords.trackName; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 0.5; font.weight: Font.DemiBold; Layout.maximumWidth: 150; elide: Text.ElideRight }
            SectionBar {}
            Item { Layout.fillWidth: true }
            ToolLabel { text: "Key"; visible: panel.roomy }
            HComboBox { implicitWidth: 64; model: Chords.rootNames; currentIndex: Chords.scaleRoot; onActivated: (i) => Chords.setKey(i, Chords.scaleIndex); tip: "Root note\nThe note the song feels at home on" }
            HComboBox { implicitWidth: 126; model: Chords.scaleNames; currentIndex: Chords.scaleIndex; onActivated: (i) => Chords.setKey(Chords.scaleRoot, i); tip: "Scale\nMajor sounds bright, minor sounds dark. The chords below are made of its notes" }
            HButton {
                text: "Under a melody"
                iconName: "mic"
                enabled: Chords.ready
                onClicked: { melodies.list = Chords.melodies(); melodies.popup(this, 0, height + 4) }
                tip: melodies.visible ? "" : "Under a melody\nFinds chords for what another track plays or sings in this section: hum a tune, and accompany it. Ask again for other chords"
                HMenu {
                    id: melodies
                    property var list: []
                    Instantiator {
                        model: melodies.list
                        delegate: HMenuItem { text: modelData.name; onTriggered: Chords.under(modelData.track) }
                        onObjectAdded: (i, item) => melodies.insertItem(i, item)
                        onObjectRemoved: (i, item) => melodies.removeItem(item)
                    }
                    HMenuItem { visible: melodies.list.length === 0; height: visible ? implicitHeight : 0; enabled: false; text: "Record or write a melody on another track first" }
                }
            }
            HButton {
                text: "Progressions"
                iconName: "dice"
                enabled: Chords.ready
                onClicked: moods.popup(this, 0, height + 4)
                tip: moods.visible ? "" : "Progressions\nReady-made chords for the whole section, by mood. Undo brings yours back"
                HMenu {
                    id: moods
                    Repeater { model: Chords.moods; HMenuItem { text: modelData; onTriggered: Chords.applyMood(index) } }
                }
            }
        }
        Toolbar {
            Layout.fillWidth: true
            enabled: Chords.ready
            opacity: enabled ? 1 : 0.4
            ToolLabel { text: "Rhythm" }
            HComboBox { implicitWidth: 130; model: Chords.rhythms; currentIndex: Chords.rhythm; onActivated: (i) => Chords.rhythm = i; tip: "Rhythm\nHow the chords are played. Changes those of the section at once" }
            Item { implicitWidth: 6 }
            ToolLabel { text: "Voicing" }
            HComboBox { implicitWidth: 126; model: Chords.voicings; currentIndex: Chords.voicing; onActivated: (i) => Chords.voicing = i; tip: "Voicing\nWhere the notes are. Smooth: they move as little as possible from one chord to the next, as pianists do" }
            Item { implicitWidth: 6 }
            ToolLabel { text: "Octave" }
            HComboBox { implicitWidth: 66; model: ["−2", "−1", "0", "+1", "+2"]; currentIndex: Chords.octave + 2; onActivated: (i) => Chords.octave = i - 2 }
            Item { implicitWidth: 6 }
            HCheckBox { text: "Bass note"; checked: Chords.bass; onToggled: Chords.bass = checked; tip: "Bass note\nThe root of each chord, low, under the others. Turn it off when another track plays the bass" }
            Item { Layout.fillWidth: true }
        }

        HFlickable {
            id: view
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: Chords.ready
            contentWidth: width
            contentHeight: page.height + 40
            T.ScrollBar.vertical: HScrollBar {}
            MouseArea { width: view.width; height: view.contentHeight; onPressed: (e) => { panel.forceActiveFocus(); e.accepted = false } }

            Column {
                id: page
                x: Math.max(18, (view.width - width) / 2)
                y: 18
                width: Math.min(view.width - 36, 1040)
                spacing: 18

                // Four bars to a line
                Item {
                    id: cards
                    readonly property int perLine: Math.min(4, Math.max(1, Chords.bars))
                    readonly property real barWidth: (width + 8) / perLine
                    width: parent.width
                    height: Math.ceil(Chords.bars / perLine) * 92 - 8
                    Repeater {
                        model: Chords.slots
                        ChordCard {
                            required property var modelData
                            required property int index
                            chord: modelData
                            selected: Chords.selected === index
                            playing: Chords.playing === index
                            x: (modelData.start / Chords.barTicks % cards.perLine) * cards.barWidth
                            y: Math.floor(modelData.bar / cards.perLine) * 92
                            width: modelData.length / Chords.barTicks * cards.barWidth - 8
                            height: 84
                            onClicked: { panel.forceActiveFocus(); Chords.select(index) }
                            onMenuRequested: { Chords.select(index); cardMenu.popup() }
                        }
                    }
                    HMenu {
                        id: cardMenu
                        HMenuItem { text: "A chord for each half"; enabled: !Chords.isHalf(Chords.selected); onTriggered: Chords.split() }
                        HMenuItem { text: "One chord for the bar"; enabled: Chords.isHalf(Chords.selected); onTriggered: Chords.join() }
                        HMenuSeparator {}
                        HMenuItem { text: "Clear"; shortcutText: "Del"; onTriggered: Chords.clear() }
                    }
                }

                Row {
                    spacing: 4
                    Repeater {
                        model: Chords.kinds
                        FilterChip {
                            text: modelData
                            checked: Chords.kind === index
                            onClicked: Chords.kind = index
                            tip: ["Simple\nThree notes: clear, for any style", "7th\nA fourth note: softer, for R&B, lo-fi, jazz", "9th\nFive notes: rich, for neo-soul and house", "sus2\nOpen, neither happy nor sad", "sus4\nWaits for the next chord"][index]
                        }
                    }
                }
                Repeater {
                    model: [true, false]
                    Column {
                        id: group
                        readonly property bool inKey: modelData
                        width: page.width
                        spacing: 8
                        ToolLabel { text: group.inKey ? "In the key" : "Colours, from elsewhere" }
                        Flow {
                            width: parent.width
                            spacing: 8
                            Repeater {
                                model: Chords.options.filter(o => o.inKey === group.inKey)
                                ChordPad {
                                    chord: modelData
                                    number: group.inKey ? index + 1 : 0
                                    onClicked: { panel.forceActiveFocus(); Chords.choose(modelData.index) }
                                    onHeard: Chords.hear(modelData.index)
                                }
                            }
                        }
                    }
                }
                ToolLabel { text: "The dots show what comes naturally after the chord before. Keys 1 to 7 write the chords of the key, ← → go from one bar to another."; width: page.width; wrapMode: Text.WordWrap }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !Chords.ready
            Column {
                anchors.centerIn: parent
                spacing: 14
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    horizontalAlignment: Text.AlignHCenter
                    text: "Select a track that plays notes: a piano, a pad, a guitar…\nIts chords appear here."
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize
                }
                HButton { anchors.horizontalCenter: parent.horizontalCenter; primary: true; text: "Choose an instrument"; onClicked: Studio.browserPageRequested(1) }
            }
        }
    }
}
