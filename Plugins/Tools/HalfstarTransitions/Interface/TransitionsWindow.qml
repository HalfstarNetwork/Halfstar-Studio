// Add what leads to the next part of the song
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property var controller
    title: "Transition"
    width: 500
    onClosed: if (controller) controller.stop()
    Connections { target: dlg.controller; function onOpenRequested() { dlg.open() } }

    component Info: Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }

    RowLayout {
        spacing: 8
        FormLabel { text: "Into" }
        HComboBox {
            Layout.fillWidth: true
            model: dlg.controller ? dlg.controller.places : []
            currentIndex: dlg.controller ? dlg.controller.place : 0
            onActivated: (i) => dlg.controller.place = i
            tip: "Into\nThe part that the transition leads to. Name the parts of your song above the bars of the Arrangement"
        }
    }
    HCheckBox {
        visible: dlg.controller && dlg.controller.alike > 1
        Layout.leftMargin: 98
        text: dlg.controller ? "The " + dlg.controller.alike + " parts called " + dlg.controller.part : ""
        checked: dlg.controller && dlg.controller.everywhere
        onToggled: dlg.controller.everywhere = checked
    }
    component Kinds: Flow {
        id: kinds
        property int from: 0
        property int to: 0
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: dlg.controller ? dlg.controller.kinds.slice(kinds.from, kinds.to) : []
            FilterChip { text: modelData.name; tip: modelData.name + "\n" + modelData.hint; implicitHeight: 28; checked: dlg.controller.kind === kinds.from + index; onClicked: dlg.controller.kind = kinds.from + index }
        }
    }
    Info { text: "A sound that is added" }
    Kinds { to: dlg.controller ? dlg.controller.sounds : 0 }
    Info { text: "Or a movement of what already plays" }
    Kinds { from: dlg.controller ? dlg.controller.sounds : 0; to: 99 }
    RowLayout {
        visible: dlg.controller && dlg.controller.moves
        spacing: 8
        FormLabel { text: "Moves" }
        HComboBox {
            Layout.fillWidth: true
            model: dlg.controller ? dlg.controller.targets : []
            currentIndex: dlg.controller ? dlg.controller.target : 0
            onActivated: (i) => dlg.controller.target = i
        }
    }
    Info { text: dlg.controller ? dlg.controller.kinds[dlg.controller.kind].hint + "." : "" }
    RowLayout {
        spacing: 8
        FormLabel { text: "Length" }
        HComboBox {
            implicitWidth: 130
            model: dlg.controller ? dlg.controller.lengths : []
            currentIndex: dlg.controller ? dlg.controller.length : 0
            onActivated: (i) => dlg.controller.length = i
        }
    }
    Info { visible: text !== ""; color: "#e5484d"; text: dlg.controller ? dlg.controller.problem : "" }

    buttons: [
        HButton { visible: dlg.controller && !dlg.controller.moves; iconName: "play"; text: "Listen"; onClicked: dlg.controller.listen() },
        Item { Layout.fillWidth: true },
        HButton { text: "Cancel"; onClicked: dlg.close() },
        HButton { primary: true; text: "Add"; onClicked: if (dlg.controller.add()) dlg.close() }
    ]
}
