// Parameters grouped in modules (like the sections of a hardware device), flowing and wrapping
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HFlickable {
    id: view
    property var params: []
    property var hiddenGroups: []   // names of modules left out
    readonly property var groups: {
        const order = [], map = {}
        for (const p of params) {
            if (hiddenGroups.indexOf(p.group) >= 0) continue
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
                Column {
                    id: grid
                    x: 10
                    anchors.top: title.bottom
                    anchors.topMargin: 6
                    spacing: 8
                    // Knobs with knobs and lists with lists: they are not as wide. The first setting stays first
                    readonly property var lists: modelData.params.filter(p => p.kind === "choice" || p.kind === "track")
                    readonly property var others: modelData.params.filter(p => p.kind !== "choice" && p.kind !== "track")
                    readonly property bool listsFirst: modelData.params[0].kind === "choice" || modelData.params[0].kind === "track"
                    Repeater {
                        // The switches are wide: over several rows they would push the knobs apart, in a narrow panel out of it
                        readonly property bool apart: grid.others.length > 4 || grid.others.reduce((w, p) => w + (p.kind === "toggle" ? 102 : 70), 20) > view.width
                        readonly property var knobs: apart ? grid.others.filter(p => p.kind !== "toggle") : grid.others
                        readonly property var switches: apart ? grid.others.filter(p => p.kind === "toggle") : []
                        model: (grid.listsFirst ? [grid.lists, knobs, switches] : [knobs, switches, grid.lists]).filter(l => l.length > 0)
                        Grid {
                            // fewer columns in a narrow panel, nothing is cut off
                            readonly property bool wide: modelData[0].kind === "choice" || modelData[0].kind === "track"
                            columns: Math.max(1, Math.min(wide ? 2 : 4, Math.floor((view.width - 14) / (wide ? 136 : 70))))
                            spacing: 6
                            Repeater {
                                model: modelData
                                delegate: Loader {
                                    sourceComponent: modelData.kind === "toggle" ? toggleC : modelData.kind === "choice" ? choiceC : modelData.kind === "track" ? trackC : knobC
                                    property var p: modelData
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    // "Freq 3" in the module "Band 3" is simply "Freq", "Tune A" in "Oscillator A" is "Tune"
    function shortName(p) {
        const n = p.group.match(/ (\d+|[A-Z])$/)
        return n && p.name.endsWith(n[0]) ? p.name.slice(0, -n[0].length) : p.name
    }
    Component { id: knobC; Knob { width: 64; height: 66; paramId: p.id; label: view.shortName(p) } }
    Component {
        id: toggleC
        HCheckBox {
            width: 96
            text: view.shortName(p)
            tip: view.shortName(p) + "\n" + p.help
            checked: Params.revision >= 0 && Params.value(p.id) >= 0.5
            onToggled: Params.setValue(p.id, checked ? 1 : 0)
        }
    }
    Component {
        id: trackC
        Column {
            id: source
            // read again when tracks are added, moved or renamed
            readonly property var tracks: Params.revision >= 0 ? Params.sidechainTracks(p.id) : []
            readonly property string label: p.name.replace(" (track)", "")
            spacing: 2
            Text { text: source.label; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1; color: Theme.textDim }
            HComboBox {
                implicitWidth: 130
                tip: source.label + "\n" + p.help
                model: source.tracks
                textRole: "name"
                currentIndex: {
                    const n = Params.revision >= 0 ? Math.round(Params.value(p.id)) : 0
                    return Math.max(0, source.tracks.findIndex(t => t.number === n))
                }
                onActivated: (i) => Params.setValue(p.id, source.tracks[i].number)
            }
        }
    }
    Component {
        id: choiceC
        Column {
            spacing: 2
            Text { text: view.shortName(p); font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1; color: Theme.textDim }
            HComboBox {
                implicitWidth: 130
                tip: view.shortName(p) + "\n" + p.help
                model: p.choices
                currentIndex: Params.revision >= 0 ? Math.round(Params.value(p.id)) : 0
                onActivated: (i) => Params.setValue(p.id, i)
            }
        }
    }
}
