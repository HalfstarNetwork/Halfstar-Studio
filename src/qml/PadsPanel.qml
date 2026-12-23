// Drum pads: the sixteen sounds, and the settings of the one that is picked
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

RowLayout {
    id: panel
    property int trackId
    property color trackColor: Theme.accent
    spacing: 16

    PadsController { id: pads; trackId: panel.trackId }

    // Pad 1 at the bottom left, as on a pad controller
    Grid {
        id: grid
        readonly property real size: Math.max(56, Math.min(118, (panel.height - 24) / 4, (panel.width * 0.55 - 24) / 4, (panel.width - 380) / 4))
        property int held: -1
        property int over: -1       // where a dragged pad would go
        columns: 4
        spacing: 8
        Layout.alignment: Qt.AlignTop
        Repeater {
            model: 16
            Rectangle {
                id: pad
                readonly property int number: (3 - Math.floor(index / 4)) * 4 + index % 4
                readonly property var info: pads.pads[number] || { name: "", note: "", empty: true }
                readonly property bool lit: grid.held === number
                width: grid.size; height: grid.size
                radius: 8
                color: lit ? panel.trackColor : info.empty ? Theme.field : Theme.dark ? Qt.lighter(Theme.panel, 1.25) : "#ffffff"
                border.width: pads.selected === number || drop.containsDrag || grid.over === number ? 2 : 1
                border.color: pads.selected === number || drop.containsDrag || grid.over === number ? Theme.accent : Theme.border
                Rectangle { visible: !pad.info.empty; x: 8; y: 8; width: 14; height: 4; radius: 2; color: pad.lit ? "#ffffff" : panel.trackColor }
                Icon { visible: pad.info.apart === true; x: 26; y: 4; size: 12; name: "mixer"; color: pad.lit ? "#ffffff" : Theme.textDim }
                Text {
                    anchors.right: parent.right; anchors.rightMargin: 8; y: 4
                    text: pad.info.note
                    color: pad.lit ? "#ffffff" : Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 2
                }
                Text {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 8 }
                    text: pad.info.empty ? "empty" : pad.info.name + (pad.info.count > 1 ? " +" + (pad.info.count - 1) : "")
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    color: pad.lit ? "#ffffff" : pad.info.empty ? Theme.textDim : Theme.text
                    font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5
                }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    hoverEnabled: true
                    preventStealing: true
                    property point from
                    function under(m) {
                        const p = mapToItem(grid, m.x, m.y), c = grid.childAt(p.x, p.y)
                        return c && c.number !== undefined ? c.number : -1
                    }
                    onPressed: (m) => { from = Qt.point(m.x, m.y); pads.selected = pad.number; grid.held = pad.number; pads.play(pad.number, true) }
                    onPositionChanged: (m) => {
                        if (!pressed) return
                        const to = under(m)
                        grid.over = Math.hypot(m.x - from.x, m.y - from.y) > 12 && to !== pad.number ? to : -1
                    }
                    onReleased: {
                        const to = grid.over
                        pads.play(pad.number, false)
                        grid.held = -1; grid.over = -1
                        if (to >= 0) pads.swap(pad.number, to)
                    }
                    onCanceled: { pads.play(pad.number, false); grid.held = -1; grid.over = -1 }
                }
                Tip { text: "Pad " + (pad.number + 1) + "\nClick to play and to edit it. Drop a sound on it, or drag it onto another pad to exchange them"; on: area.containsMouse && !area.pressed }
                StudioDropArea {
                    id: drop
                    anchors.fill: parent
                    effects: false
                    onItemsDropped: (items) => { let at = pad.number; for (const i of items) if (at < 16) pads.setSound(at++, i) }
                }
            }
        }
    }

    HFlickable {
        id: side
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: width
        contentHeight: settings.implicitHeight
        T.ScrollBar.vertical: HScrollBar {}

        ColumnLayout {
            id: settings
            width: side.width - 14
            spacing: 12
            GridLayout {
                Layout.fillWidth: true
                columns: settings.width < 460 ? 1 : 2       // one above the other in a small window
                columnSpacing: 16
                rowSpacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Text { text: "Kit"; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                    HComboBox {
                        id: kit
                        Layout.fillWidth: true
                        Layout.maximumWidth: 260
                        tip: "Kit\nFills the pads with a kit of yours, or with the drums of a sound pack"
                        model: ["— choose —"].concat(pads.kits)
                        onActivated: (i) => { if (i > 0) pads.loadKit(i - 1) }
                    }
                    HIconButton { iconName: "folder"; tip: "Kit\nKeep it for other songs, make one from a folder of drums, or tune its drums to the key of the song"; onClicked: pads.showKitMenu() }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Text { text: "Repeat"; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                    HComboBox {
                        readonly property var ticks: [0, 96, 48, 32, 24, 16, 12, 8]
                        implicitWidth: 92
                        tip: "Repeat\nHold a pad: it plays again and again, in time with the song, for hi-hats and rolls. Record writes them on the grid. It works with every instrument"
                        model: ["Off", "1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32", "1/32 T"]
                        currentIndex: Math.max(0, ticks.indexOf(Studio.noteRepeat))
                        onActivated: (i) => Studio.noteRepeat = ticks[i]
                    }
                    Item { Layout.fillWidth: true }
                    HButton { text: "Outputs"; iconName: "mixer"; tip: "Outputs\nGive a pad a track of its own, with its fader and its effects: a reverb on the snare alone, for example"; onClicked: pads.showOutputs() }
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: pads.pads.length ? "Pad " + (pads.selected + 1) + " · " + (pads.pads[pads.selected].empty ? "empty" : pads.pads[pads.selected].name) : ""
                    color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 0.5; font.weight: Font.DemiBold
                }
                HIconButton { iconName: "left"; tip: "The sound before it\nIn its folder: another kick for a kick"; enabled: pads.sounds.length > 0; onClicked: pads.browse(-1) }
                HIconButton { iconName: "right"; tip: "The next sound\nIn its folder: another kick for a kick"; enabled: pads.sounds.length > 0; onClicked: pads.browse(1) }
                HButton { text: "Load a sound…"; onClicked: pads.loadDialog() }
                HIconButton { iconName: "trash"; tip: "Empty this pad"; enabled: pads.pads.length > 0 && !pads.pads[pads.selected].empty; onClicked: pads.clear(pads.selected) }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 8
                Repeater {
                    model: pads.params
                    delegate: Loader {
                        property var p: modelData
                        sourceComponent: p.kind === "toggle" ? toggle : p.kind === "choice" ? choice : knob
                    }
                }
            }
            // Its sounds: more can be dropped anywhere around them
            Item {
                Layout.fillWidth: true
                implicitHeight: several.implicitHeight
                visible: pads.sounds.length > 0
                ColumnLayout {
                    id: several
                    anchors.left: parent.left; anchors.right: parent.right
                    spacing: 8
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text { text: "Sounds"; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                        HComboBox {
                            visible: pads.sounds.length > 1
                            implicitWidth: 210
                            tip: "Which sound a hit plays\nTwo hits of a drummer are never the same: give the pad several recordings of the same drum. Or play them together, a clap over a snare"
                            model: ["One after the other", "One by chance", "By strength, softest first", "All together"]
                            currentIndex: pads.pick
                            onActivated: (i) => pads.pick = i
                        }
                        Item { Layout.fillWidth: true }
                        HButton { text: "Add a sound…"; enabled: pads.sounds.length < 8; onClicked: pads.addDialog() }
                    }
                    Flow {
                        Layout.fillWidth: true
                        visible: pads.sounds.length > 1
                        spacing: 6
                        Repeater {
                            model: pads.sounds
                            Rectangle {
                                width: chip.implicitWidth + 12; height: 28; radius: 6
                                color: Theme.field
                                border.width: 1; border.color: more.containsDrag ? Theme.accent : Theme.border
                                RowLayout {
                                    id: chip
                                    anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                                    spacing: 2
                                    Text {
                                        text: (index + 1) + "  " + modelData
                                        elide: Text.ElideRight
                                        Layout.maximumWidth: 170
                                        color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5
                                    }
                                    HIconButton { visible: index > 0; implicitWidth: 22; implicitHeight: 22; iconName: "left"; tip: "One place earlier"; onClicked: pads.advance(index) }
                                    HIconButton { visible: pads.sounds.length > 1; implicitWidth: 22; implicitHeight: 22; iconName: "win-close"; iconSize: 9; tip: "Remove this sound"; onClicked: pads.removeSound(index) }
                                }
                            }
                        }
                    }
                }
                StudioDropArea { id: more; anchors.fill: parent; effects: false; onItemsDropped: (items) => pads.addSounds(items) }
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "Play them with the bottom letters of the keyboard or with a pad controller (C3 and up). In the Sequencer, every pad that has a sound gets its own row."
                color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5
            }
        }
    }

    Component { id: knob; Knob { width: 64; height: 66; label: p.label; paramId: p.id } }
    Component {
        id: toggle
        HCheckBox {
            text: p.label
            tip: p.label + "\n" + Params.help(p.name)
            checked: Params.revision >= 0 && Params.value(p.id) >= 0.5
            onToggled: Params.setValue(p.id, checked ? 1 : 0)
        }
    }
    Component {
        id: choice
        Column {
            spacing: 2
            Text { text: p.label; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1; color: Theme.textDim }
            HComboBox {
                implicitWidth: 110
                tip: p.label + "\n" + Params.help(p.name)
                model: p.choices
                currentIndex: Params.revision >= 0 ? Math.round(Params.value(p.id)) : 0
                onActivated: (i) => Params.setValue(p.id, i)
            }
        }
    }
}
