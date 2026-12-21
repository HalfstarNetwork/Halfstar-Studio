// Parameters grouped in modules (like the sections of a hardware device), flowing and wrapping
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HFlickable {
    id: view
    property var params: []
    readonly property var groups: {
        const order = [], map = {}
        for (const p of params) {
            if (!map[p.group]) { map[p.group] = []; order.push(p.group) }
            map[p.group].push(p)
        }
        return order.map(g => ({ name: g, params: map[g] }))
    }
    clip: true
    contentWidth: width
    contentHeight: flow.implicitHeight
    T.ScrollBar.vertical: HScrollBar {}

    Flow {
        id: flow
        width: view.width
        spacing: 8
        Repeater {
            model: view.groups
            Rectangle {
                width: Math.max(grid.implicitWidth, title.implicitWidth) + 20
                height: grid.implicitHeight + title.implicitHeight + 22
                radius: 8
                color: Theme.dark ? Qt.lighter(Theme.panel, 1.06) : "#ffffff"
                border.width: 1
                border.color: Theme.border
                Text {
                    id: title
                    x: 10; y: 7
                    text: modelData.name.toUpperCase()
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize - 2
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.5
                    color: Theme.textDim
                }
                Grid {
                    id: grid
                    x: 10
                    anchors.top: title.bottom
                    anchors.topMargin: 6
                    // lists are wide: fewer columns in a narrow panel, nothing is cut off
                    columns: modelData.params.some(p => p.kind === "choice") ? Math.max(1, Math.min(4, Math.floor((view.width - 14) / 136))) : Math.max(1, Math.min(4, Math.floor((view.width - 14) / 70)))
                    spacing: 6
                    Repeater {
                        model: modelData.params
                        delegate: Loader {
                            sourceComponent: modelData.kind === "toggle" ? toggleC : modelData.kind === "choice" ? choiceC : knobC
                            property var p: modelData
                        }
                    }
                }
            }
        }
    }
    Component { id: knobC; Knob { width: 64; height: 66; paramId: p.id } }
    Component {
        id: toggleC
        HCheckBox {
            width: 96
            text: p.name
            tip: p.name + "\n" + Params.help(p.name)
            checked: Params.revision >= 0 && Params.value(p.id) >= 0.5
            onToggled: Params.setValue(p.id, checked ? 1 : 0)
        }
    }
    Component {
        id: choiceC
        Column {
            spacing: 2
            Text { text: p.name; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1; color: Theme.textDim }
            HComboBox {
                implicitWidth: 130
                tip: p.name + "\n" + Params.help(p.name)
                model: p.choices
                currentIndex: Params.revision >= 0 ? Math.round(Params.value(p.id)) : 0
                onActivated: (i) => Params.setValue(p.id, i)
            }
        }
    }
}
