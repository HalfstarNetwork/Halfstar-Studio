// Control: macros on top, LFOs and MIDI controllers under them
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: panel
    color: Theme.panel

    // What has just been made from the menu of a knob is brought in sight, and stays lit for a moment
    function reveal() {
        const what = Control.show, param = what.slice(what.indexOf(":") + 1)
        const cards = what.startsWith("lfo:") ? lfoCards : macroCards
        for (let i = cards.count - 1; i >= 0; --i) {
            const card = cards.itemAt(i)
            if (!card || !card.moves(param)) continue
            const y = card.mapToItem(page, 0, 0).y
            view.contentY = Math.max(0, Math.min(y - 30, view.contentHeight - view.height))
            break
        }
        putOut.restart()
    }
    Timer { id: look; interval: 80; running: Control.show !== "" && panel.visible; onTriggered: panel.reveal() }     // once it is laid out
    Timer { id: putOut; interval: 1600; onTriggered: Control.show = "" }

    component Title: Text {
        color: Theme.text
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize + 0.5
        font.weight: Font.DemiBold
    }
    component Note: Text {
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 0.5
        wrapMode: Text.WordWrap
    }
    component Card: Rectangle {
        property bool lit: false
        radius: 8
        color: Theme.dark ? Qt.lighter(Theme.panel, 1.06) : "#ffffff"
        border.width: lit ? 2 : 1
        border.color: lit ? Theme.accent : Theme.border
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // A setting waits for a knob of the controller
        Rectangle {
            visible: Control.learning !== ""
            Layout.fillWidth: true
            implicitHeight: 40
            color: Theme.accentSoft
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 10
                Text { Layout.fillWidth: true; elide: Text.ElideRight; text: "Move a knob or a fader of your MIDI controller to give it “" + Control.learning + "”"; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                HButton { text: "Cancel"; onClicked: Control.cancelLearning() }
            }
        }

        HFlickable {
            id: view
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 14
            clip: true
            contentWidth: width
            contentHeight: page.implicitHeight
            T.ScrollBar.vertical: HScrollBar {}

            ColumnLayout {
                id: page
                width: view.width - 10
                spacing: 10

                Title { text: "Macros" }
                Note { Layout.fillWidth: true; text: "One knob that moves several settings. Right-click any knob or fader › Move with a macro." }
                Grid {
                    id: macroGrid
                    Layout.fillWidth: true
                    columns: page.width > 1080 ? 4 : page.width > 540 ? 2 : 1
                    spacing: 8
                    Repeater {
                        id: macroCards
                        model: Control.macros
                        Card {
                            id: card
                            function moves(param) { return info.targets.some(t => t.param === param) }
                            lit: Control.show.startsWith("macro:") && moves(Control.show.slice(6))
                            readonly property int macro: index
                            readonly property var info: modelData
                            width: (macroGrid.width - (macroGrid.columns - 1) * macroGrid.spacing) / macroGrid.columns
                            height: Math.max(88, body.implicitHeight + 16)
                            RowLayout {
                                id: body
                                x: 8; y: 8
                                width: parent.width - 16
                                spacing: 8
                                Knob { Layout.alignment: Qt.AlignTop; implicitWidth: 64; implicitHeight: 72; paramId: card.info.id; label: "Amount" }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignTop
                                    spacing: 4
                                    RowLayout {
                                        spacing: 4
                                        HTextField {
                                            Layout.fillWidth: true
                                            implicitHeight: 26
                                            text: card.info.name
                                            maximumLength: 32
                                            tip: "Name of the macro"
                                            onEditingFinished: { if (text !== card.info.name) Control.renameMacro(card.macro, text); focus = false }
                                        }
                                        HIconButton { iconName: "midi"; implicitWidth: 28; tip: "Learn from a MIDI controller\nThen move the knob that should turn this macro, or press a key of your keyboard harder"; onClicked: Control.learnMacro(card.macro) }
                                    }
                                    Note { visible: card.info.targets.length === 0; Layout.fillWidth: true; text: "Moves nothing yet" }
                                    Repeater {
                                        model: card.info.targets
                                        ColumnLayout {
                                            id: target
                                            readonly property var info: modelData
                                            spacing: 0
                                            RowLayout {
                                                Text { Layout.fillWidth: true; elide: Text.ElideRight; text: target.info.label; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 0.5 }
                                                HIconButton { implicitWidth: 28; implicitHeight: 24; iconName: "trash"; iconSize: 13; tip: "Unlink this setting"; onClicked: Control.unlinkMacro(card.macro, target.info.param) }
                                            }
                                            RowLayout {
                                                spacing: 6
                                                ValueBox { implicitWidth: 48; label: "From"; suffix: " %"; tip: "Where the setting is when the macro is at 0 %"; value: target.info.from; onEdited: (v, done) => Control.setRange(card.macro, target.info.param, v, target.info.to, done) }
                                                ValueBox { implicitWidth: 48; label: "To"; suffix: " %"; defaultValue: 100; tip: "Where the setting is when the macro is at 100 %. Lower than From: it turns backwards"; value: target.info.to; onEdited: (v, done) => Control.setRange(card.macro, target.info.param, target.info.from, v, done) }
                                                Text { Layout.fillWidth: true; Layout.topMargin: 14; wrapMode: Text.WordWrap; text: target.info.range; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1.5 }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Title { Layout.topMargin: 10; text: "LFOs" }
                Note { Layout.fillWidth: true; text: "They move a setting in time with the song, while it plays. Draw the movement by hand, or take one from Shapes. Right-click any knob or fader › Move with an LFO." }
                Grid {
                    id: lfoGrid
                    Layout.fillWidth: true
                    visible: Control.lfos.length > 0
                    columns: page.width > 980 ? 2 : 1
                    spacing: 8
                    Repeater {
                        id: lfoCards
                        model: Control.lfos
                        Card {
                            id: lfo
                            function moves(param) { return info.param === param }
                            lit: Control.show === "lfo:" + info.param
                            readonly property var info: modelData
                            readonly property var params: Params.lfoParams(info.prefix)
                            width: (lfoGrid.width - (lfoGrid.columns - 1) * lfoGrid.spacing) / lfoGrid.columns
                            height: lfoBody.implicitHeight + 16
                            ColumnLayout {
                                id: lfoBody
                                x: 10; y: 8
                                width: parent.width - 20
                                spacing: 4
                                RowLayout {
                                    HCheckBox { checked: lfo.info.on; tip: "On / off"; onToggled: Control.setLfoOn(lfo.info.id, checked) }
                                    Text { Layout.fillWidth: true; elide: Text.ElideRight; text: lfo.info.label; color: lfo.info.on ? Theme.text : Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
                                    HButton { flat: true; text: "Shapes"; tip: "Ready-made movements\nPump, gates, stairs, swell… to use as they are, or to change by hand"; onClicked: graph.showShapes() }
                                    HIconButton { implicitWidth: 26; implicitHeight: 26; iconName: "trash"; iconSize: 13; tip: "Remove this LFO"; onClicked: Control.removeLfo(lfo.info.id) }
                                }
                                RowLayout {
                                    spacing: 10
                                    opacity: lfo.info.on ? 1 : 0.5
                                    LfoGraph { id: graph; Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumWidth: 70; lfo: lfo.info.id }
                                    ColumnLayout {
                                        spacing: 4
                                        Repeater {
                                            model: lfo.params.filter(p => p.kind === "choice")
                                            HComboBox {
                                                implicitWidth: 142
                                                implicitHeight: 26
                                                tip: modelData.name + "\n" + Params.help(modelData.name, modelData.group)
                                                model: modelData.choices
                                                currentIndex: Params.revision >= 0 ? Math.round(Params.value(modelData.id)) : 0
                                                onActivated: (i) => Params.setValue(modelData.id, i)
                                            }
                                        }
                                    }
                                    Repeater {
                                        model: lfo.params.filter(p => p.kind === "knob")
                                        Knob { implicitWidth: 56; implicitHeight: 62; paramId: modelData.id; label: modelData.name }
                                    }
                                }
                            }
                        }
                    }
                }

                Title { Layout.topMargin: 10; text: "MIDI controllers" }
                Note { Layout.fillWidth: true; text: "A knob or a fader of your keyboard moves a setting. Right-click any knob or fader › Learn from a MIDI controller. It takes hold when it passes the current value, so nothing jumps." }
                Repeater {
                    model: Control.links
                    RowLayout {
                        Layout.maximumWidth: 560
                        spacing: 10
                        Icon { Layout.preferredWidth: 16; Layout.preferredHeight: 16; name: "midi"; size: 16; color: Theme.textDim }
                        Text { Layout.preferredWidth: 130; text: modelData.controller; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                        Text { Layout.fillWidth: true; elide: Text.ElideRight; text: modelData.label; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                        HIconButton { implicitWidth: 26; implicitHeight: 26; iconName: "trash"; iconSize: 13; tip: "Forget this controller"; onClicked: Control.forget(modelData.param) }
                    }
                }
            }
        }
    }
}
