// The feel of a record given to notes: heard while it is chosen
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property var controller
    title: "Feel"
    width: 560
    onClosed: if (controller) controller.cancel()       // nothing to take back after "Apply"
    onOpened: naming.visible = false
    Connections {
        target: dlg.controller
        function onOpenRequested() { dlg.open() }
        function onCloseRequested() { dlg.close() }
    }

    component Info: Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }

    Info { text: "How your notes are played: a little early, a little late, louder or softer on each step. Press play and listen while you choose." }
    RowLayout {
        spacing: 8
        FormLabel { text: "Play like" }
        HComboBox {
            Layout.fillWidth: true
            model: dlg.controller ? dlg.controller.sources : []
            currentIndex: dlg.controller ? dlg.controller.source : 0
            onActivated: (i) => dlg.controller.source = i
            tip: "Play like\nA swing, a feel that you kept, or what is heard in the loop section: a sample, a drum loop, another track"
        }
        HIconButton { visible: dlg.controller && dlg.controller.heard; iconName: "save"; tip: "Keep this feel\nTo use it in other songs"; onClicked: { naming.visible = true; keepName.text = ""; keepName.forceActiveFocus() } }
        HIconButton { visible: dlg.controller && dlg.controller.mine; iconName: "trash"; tip: "Delete this feel"; onClicked: dlg.controller.forget() }
    }
    RowLayout {
        id: naming
        visible: false
        spacing: 8
        FormLabel { text: "Its name" }
        HTextField { id: keepName; Layout.fillWidth: true; maximumLength: 40; onAccepted: keepButton.clicked() }
        HButton { id: keepButton; text: "Keep"; enabled: keepName.text.trim() !== ""; onClicked: { if (!enabled) return; dlg.controller.keep(keepName.text); naming.visible = false } }
    }

    // Each step: how loud, and on which side of its line
    Rectangle {
        id: graph
        Layout.fillWidth: true
        implicitHeight: 92
        radius: 8
        color: Theme.field
        border.width: 1
        border.color: Theme.border
        Row {
            id: columns
            anchors.fill: parent
            anchors.margins: 10
            Repeater {
                model: dlg.controller ? dlg.controller.steps : []
                Item {
                    readonly property int count: dlg.controller.steps.length
                    width: columns.width / count
                    height: columns.height
                    Rectangle { x: parent.width / 2; width: 1; height: parent.height; color: index % 4 === 0 ? Theme.borderStrong : Theme.border }
                    Rectangle {
                        width: Math.max(3, Math.min(9, parent.width * 0.32))
                        height: parent.height * Math.max(0.08, (1 + (modelData.loud - 1) * dlg.controller.accents) / 1.6)
                        x: parent.width / 2 - width / 2 + modelData.late * dlg.controller.timing * parent.width / 2
                        anchors.bottom: parent.bottom
                        radius: 2
                        color: index % 4 === 0 ? Theme.accent : Qt.lighter(Theme.accent, 1.3)
                    }
                }
            }
        }
    }
    GridLayout {
        columns: 3
        columnSpacing: 10
        rowSpacing: 8
        FormLabel { text: "Timing" }
        HSlider { Layout.fillWidth: true; from: 0; to: 1; value: dlg.controller ? dlg.controller.timing : 1; onMoved: dlg.controller.timing = value }
        Info { Layout.fillWidth: false; Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight; text: Math.round((dlg.controller ? dlg.controller.timing : 0) * 100) + " %" }
        FormLabel { text: "Accents" }
        HSlider { Layout.fillWidth: true; from: 0; to: 1; value: dlg.controller ? dlg.controller.accents : 1; onMoved: dlg.controller.accents = value }
        Info { Layout.fillWidth: false; Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight; text: Math.round((dlg.controller ? dlg.controller.accents : 0) * 100) + " %" }
    }
    Info { text: "Tracks" }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: dlg.controller ? dlg.controller.tracks : []
            FilterChip { text: modelData.name; tint: modelData.color; checked: modelData.on; onClicked: dlg.controller.toggleTrack(modelData.id) }
        }
    }

    buttons: [
        HButton { iconName: Studio.playing ? "stop" : "play"; text: Studio.playing ? "Stop" : "Play"; onClicked: Studio.togglePlay() },
        Item { Layout.fillWidth: true },
        HButton { text: "Cancel"; onClicked: dlg.close() },
        HButton { primary: true; text: "Apply"; onClicked: dlg.controller.accept() }
    ]
}
