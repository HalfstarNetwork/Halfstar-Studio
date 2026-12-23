// The guided tour: a small card in a corner, that can be moved, with one thing to do at a time
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Item {
    id: card
    readonly property int step: Guide.step
    readonly property var keys: Shortcuts.keys
    function key(name) { return keys[name] ? " (" + keys[name] + ")" : "" }
    // title, what to do, and the button that brings there
    readonly property var pages: [
        { title: "Your first song, step by step?", text: Guide.ready || Guide.step !== 0 ? "Six small things to do, in this project. It takes about five minutes, and everything can be undone." : "Choose a template to begin with: it comes with sounds, tracks and a tempo." },
        { title: "Listen", text: "Press Play" + key("play") + ". A few bars play over and over: this is the loop section. The next steps can be done while it plays.", go: "Play" },
        { title: "Change the beat", text: "In the Sequencer" + key("sequencer") + ", each row is a sound and each cell a moment. Click some cells while it plays, to add or remove hits.", go: "Open the Sequencer", panel: "Sequencer" },
        { title: "Write a melody", text: "In the Piano roll" + key("pianoroll") + ", click to add a note and drag it to move it. Higher is a higher note, further right is later.", go: "Open a melody" },
        { title: "Make it longer", text: "In the Arrangement" + key("arrangement") + ", click a clip and press Ctrl+D: a copy comes right after it. Change one, and the other follows.", go: "Open the Arrangement", panel: "Arrangement" },
        { title: "Balance the sounds", text: "In the Mixer" + key("mixer") + ", every track has a fader. Move one until nothing hides the rest.", go: "Open the Mixer", panel: "Mixer" },
        { title: "Share it", text: "Export" + key("export") + " makes a file of your song, to send or to put online. Have a look: nothing is written until you confirm.", go: "Open the export" },
        { title: "You made a song", text: "You know the way now. Hold the mouse on any button to read what it does, and find this tour again in the Help menu." }
    ]
    readonly property var page: pages[Math.max(0, step)]

    visible: step >= 0
    width: 330
    height: col.implicitHeight + 30
    // In the corner, until it is moved. Always inside the window
    property real dx: 0
    property real dy: 0
    x: Math.max(8, Math.min(parent.width - width - 8, parent.width - width - 18 + dx))
    y: Math.max(8, Math.min(parent.height - height - 8, parent.height - height - 18 + dy))

    MenuSurface { anchors.fill: parent }
    MouseArea {         // nothing goes through to the editor behind, not even the hints of its buttons
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        property point from
        onPressed: (e) => from = Qt.point(e.x, e.y)
        onPositionChanged: (e) => { if (pressedButtons & Qt.LeftButton) { card.dx = card.x + e.x - from.x - (card.parent.width - card.width - 18); card.dy = card.y + e.y - from.y - (card.parent.height - card.height - 18) } }
        onWheel: (e) => e.accepted = true
    }

    ColumnLayout {
        id: col
        x: 16; y: 14
        width: parent.width - 32
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 5
            // One dot for each step
            Repeater {
                model: Guide.steps
                Rectangle {
                    implicitWidth: index + 1 === card.step ? 18 : 6
                    implicitHeight: 6
                    radius: 3
                    color: index + 1 < card.step || (index + 1 === card.step) ? Theme.accent : Theme.borderStrong
                }
            }
            Item { Layout.fillWidth: true }
            HIconButton { implicitWidth: 24; implicitHeight: 24; iconName: "win-close"; tip: "Leave the tour\nIt can be started again from the Help menu"; onClicked: Guide.close() }
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: Guide.succeeded ? "Well done" : card.page.title
            color: Guide.succeeded ? Theme.accent : Theme.text
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize + 2
            font.weight: Font.DemiBold
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: card.page.text
            color: Theme.textDim
            lineHeight: 1.15
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize
        }
        RowLayout {
            Layout.topMargin: 4
            enabled: !Guide.succeeded
            spacing: 8
            HButton { Layout.leftMargin: -14; visible: card.step > 0 && card.step <= Guide.steps; flat: true; text: "Skip"; onClicked: Guide.next() }
            Item { Layout.fillWidth: true }
            HButton { visible: card.step === 0; flat: true; text: "No, thank you"; onClicked: Guide.close() }
            HButton { visible: card.step === 0; primary: true; text: Guide.ready ? "Start" : "Choose a template"; onClicked: Guide.start() }
            HButton { visible: card.page.go !== undefined && card.page.panel !== Studio.currentPanel; primary: true; text: card.page.go || ""; onClicked: Guide.showMe() }
            HButton { visible: card.step > Guide.steps; primary: true; text: "Done"; onClicked: Guide.close() }
        }
    }
}
