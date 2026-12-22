// Take the sound of a clip apart: which parts, then how far it is
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property var controller
    readonly property bool busy: controller ? controller.busy : false
    title: "Split a sound"
    width: 520
    Connections {
        target: dlg.controller
        function onOpenRequested() { dlg.open() }
        function onDone() { dlg.close() }
    }

    component Info: Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }

    Info { text: (dlg.controller ? "“" + dlg.controller.sound + "”: " : "") + "each part goes to a track of its own. Together, they are the original again." }
    Repeater {
        model: dlg.controller ? dlg.controller.ways : []
        T.AbstractButton {
            id: card
            readonly property bool chosen: dlg.controller.way === index
            Layout.fillWidth: true
            enabled: !dlg.busy
            hoverEnabled: true
            implicitHeight: words.implicitHeight
            background: Rectangle {
                radius: 8
                color: card.chosen ? Theme.accentSoft : card.hovered ? Theme.hover : Theme.control
                border.width: card.chosen || card.visualFocus ? 2 : 0
                border.color: Theme.accent
            }
            contentItem: Column {
                id: words
                spacing: 2
                leftPadding: 12; rightPadding: 12; topPadding: 9; bottomPadding: 9
                Text { text: modelData.name; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
                Text { width: card.width - 28; wrapMode: Text.WordWrap; text: modelData.hint; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
            }
            onClicked: dlg.controller.way = index
        }
    }
    HSlider { visible: dlg.busy; Layout.fillWidth: true; enabled: false; from: 0; to: 1; value: dlg.controller ? dlg.controller.progress : 0; handle: Item {} }
    Info { visible: dlg.busy; text: "You can close this window and go on working: the tracks appear when it is done." }
    Info { visible: text !== ""; color: "#e5484d"; text: dlg.controller ? dlg.controller.problem : "" }

    buttons: [
        Item { Layout.fillWidth: true },
        HButton { visible: dlg.busy; text: "Stop"; onClicked: dlg.controller.cancel() },
        HButton { text: "Close"; onClicked: dlg.close() },
        HButton { primary: true; enabled: !dlg.busy; iconName: "crossfade"; text: dlg.busy ? "Splitting…" : "Split"; onClicked: dlg.controller.split() }
    ]
}
