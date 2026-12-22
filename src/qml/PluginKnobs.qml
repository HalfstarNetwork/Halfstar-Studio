// The sounds of a plugin from elsewhere, its settings that were given a knob in the app, and how to add others
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

ColumnLayout {
    id: root
    property alias prefix: settings.prefix
    property bool above: false          // the editor of the plugin is over it
    readonly property bool hasKnobs: settings.knobs.length > 0
    spacing: 10
    PluginSettings { id: settings }

    RowLayout {
        visible: settings.programs.length > 1
        spacing: 4
        HIconButton { iconName: "left"; tip: "Previous sound"; enabled: settings.program > 0; onClicked: settings.program = settings.program - 1 }
        HComboBox {
            Layout.fillWidth: true
            Layout.maximumWidth: 280
            tip: "Sounds of the plugin\nThe ones it came with. Its settings are replaced"
            model: settings.programs
            currentIndex: settings.program
            onModelChanged: currentIndex = Qt.binding(() => settings.program)
            onActivated: (i) => settings.program = i
        }
        HIconButton { iconName: "right"; tip: "Next sound"; enabled: settings.program + 1 < settings.programs.length; onClicked: settings.program = settings.program + 1 }
    }

    RowLayout {
        spacing: 8
        HButton {
            visible: settings.lastMoved !== ""
            primary: true
            text: "Add “" + (settings.lastMoved.length > 24 ? settings.lastMoved.slice(0, 23) + "…" : settings.lastMoved) + "”"
            tip: "Add the last knob you moved\nIt gets a knob here, to automate it or to move it with an LFO, a macro or a controller"
            onClicked: settings.addLastMoved()
        }
        HButton {
            visible: settings.outputs > 0
            text: "Outputs"
            iconName: "mixer"
            tip: "Outputs\nGive a sound of this plugin a track of its own, with its fader and its effects: the snare of a drum machine, for example"
            onClicked: settings.showOutputs()
        }
        HButton {
            id: more
            text: "Add a knob"
            iconName: "plus"
            tip: chooser.visible ? "" : "Add a knob\nChoose among all the settings of the plugin"
            onClicked: chooser.open()
            T.Popup {
                id: chooser
                y: more.height + 4
                width: 300
                height: 340
                padding: 8
                focus: true
                background: MenuSurface {}
                onOpened: { search.text = ""; list.model = settings.find(""); search.forceActiveFocus() }
                function choose(i) { const s = list.model[i]; if (s) { settings.add(s.id); close() } }
                contentItem: ColumnLayout {
                    spacing: 6
                    HTextField {
                        id: search
                        Layout.fillWidth: true
                        placeholderText: "Search…"
                        onTextChanged: { list.model = settings.find(text); list.currentIndex = 0 }
                        Keys.onDownPressed: list.incrementCurrentIndex()
                        Keys.onUpPressed: list.decrementCurrentIndex()
                        onAccepted: chooser.choose(list.currentIndex)
                    }
                    HListView {
                        id: list
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: []
                        delegate: Rectangle {
                            width: list.width - 8
                            height: 26
                            radius: 5
                            color: ListView.isCurrentItem ? Theme.accent : hover.hovered ? Theme.hover : "transparent"
                            HoverHandler { id: hover }
                            TapHandler { onTapped: chooser.choose(index) }
                            Text {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                                text: modelData.name
                                color: parent.ListView.isCurrentItem ? "#ffffff" : Theme.text
                                font.family: Theme.fontFamily
                                font.pointSize: Theme.fontSize
                            }
                        }
                    }
                    Text {
                        visible: list.count === 0
                        Layout.fillWidth: true
                        text: "Nothing found"
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pointSize: Theme.fontSize
                    }
                }
            }
        }
    }
    Text {
        visible: settings.knobs.length === 0
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: root.above ? "To automate a setting of this plugin, or to move it with an LFO, a macro or a MIDI controller: turn its knob, then add it here."
                        : "The controls of this plugin are in its own window. Give a knob here to the ones you want to automate, or to move with an LFO, a macro or a MIDI controller: turn it in the window, then add it."
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }
    ParamModules {
        visible: settings.knobs.length > 0
        Layout.fillWidth: true
        Layout.fillHeight: true
        params: settings.knobs
    }
    Item { visible: settings.knobs.length === 0 && !root.above; Layout.fillHeight: true }
}
