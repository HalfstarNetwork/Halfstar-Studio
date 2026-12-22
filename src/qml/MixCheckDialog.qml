// What an engineer would notice first in the mix, and a button to repair each of them
import QtQuick
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    title: "Check the mix"
    width: 600

    Text {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: Mixes.findings.length ? "Repair what you agree with, one at a time: each is undone on its own. Your ears have the last word."
                                    : "Nothing to repair: no clipping, the low notes are in the middle, and what matters is heard."
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }
    HListView {
        id: view
        visible: count > 0
        Layout.fillWidth: true
        implicitHeight: Math.min(360, contentHeight)
        spacing: 8
        clip: true
        model: Mixes.findings
        delegate: Rectangle {
            width: view.width
            implicitHeight: row.implicitHeight + 20
            radius: 8
            color: Theme.field
            border.width: 1
            border.color: Theme.border
            opacity: modelData.done ? 0.6 : 1
            RowLayout {
                id: row
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: 12
                spacing: 12
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: modelData.title; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
                    Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: modelData.text; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                }
                HButton {
                    visible: modelData.fix !== ""
                    enabled: !modelData.done
                    text: modelData.done ? "Done" : modelData.fix
                    onClicked: { const i = index; Qt.callLater(() => Mixes.repair(i)) }
                }
            }
        }
    }
    buttons: [
        Item { Layout.fillWidth: true },
        HButton { text: "Listen again"; onClicked: Mixes.check() },
        HButton { primary: true; text: "Close"; onClicked: dlg.close() }
    ]
}
