// Start a session, join one, see who is there and talk
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property var controller
    readonly property string state: controller ? controller.state : "off"
    readonly property bool active: state === "hosting" || state === "joined" || state === "reconnecting"
    title: active ? "Session" : "Work together"
    width: 560
    Connections { target: dlg.controller; function onOpenRequested() { dlg.open() } }

    component Info: Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
    component Head: Text { color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 0.5; font.weight: Font.DemiBold }

    Text {
        visible: dlg.controller && dlg.controller.problem !== ""
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
        text: dlg.controller ? dlg.controller.problem : ""
        color: "#e5484d"
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }

    // ---- Nobody yet ----
    ColumnLayout {
        visible: !dlg.active
        enabled: dlg.state === "off"
        Layout.fillWidth: true
        spacing: 12
        RowLayout {
            spacing: 10
            FormLabel { text: "Your name" }
            HTextField { id: who; Layout.fillWidth: true; maximumLength: 32; text: dlg.controller ? dlg.controller.myName : ""; onEditingFinished: dlg.controller.myName = text; tip: "What the others see" }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
        Head { text: "Start a session" }
        Info { text: "The project that is open now is shared from this computer. The others need an invitation, and Halfstar Studio " + Studio.version + "." }
        HButton { primary: true; iconName: "people"; text: "Start"; tip: "Opens this project to the people you invite"; onClicked: { dlg.controller.myName = who.text; dlg.controller.start() } }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
        Head { text: "Join a session" }
        RowLayout {
            spacing: 8
            HTextField { id: invite; Layout.fillWidth: true; placeholderText: "Paste the invitation"; onAccepted: joinButton.clicked() }
            HButton { id: joinButton; primary: invite.text !== ""; enabled: invite.text.trim() !== ""; text: dlg.state === "connecting" ? "Connecting…" : "Join"; onClicked: { dlg.controller.myName = who.text; dlg.controller.join(invite.text) } }
        }
        Info { text: "Their project opens in place of yours. Only join people you trust: a project can load the plugins installed on your computer." }
    }

    // ---- In a session ----
    ColumnLayout {
        visible: dlg.active
        Layout.fillWidth: true
        spacing: 12
        Info { visible: dlg.state === "reconnecting"; text: "The connection was lost, trying again… You can keep working: your changes are sent when it is back." }
        ColumnLayout {
            visible: dlg.state === "hosting"
            Layout.fillWidth: true
            spacing: 6
            Head { text: "Invitation" }
            RowLayout {
                spacing: 8
                HTextField { Layout.fillWidth: true; readOnly: true; text: dlg.controller ? dlg.controller.invitation : ""; font.family: Theme.monoFamily; tip: "Whoever has it can join until you close the session" }
                HButton { primary: true; iconName: "copy"; text: "Copy"; onClicked: dlg.controller.copyInvitation() }
            }
            Info {
                font.pointSize: Theme.fontSize - 1
                text: "Works at once on the same network, or with a VPN such as Tailscale. Over the internet: forward the port " + (dlg.controller ? dlg.controller.port : "") + " (TCP) to this computer in your router, and write your public address in the options of the plugin. If Windows asks, allow Halfstar Studio on private networks."
            }
        }
        Head { text: "People" }
        Repeater {
            model: dlg.active ? dlg.controller.people : []
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Rectangle {
                    implicitWidth: 26; implicitHeight: 26; radius: 13
                    color: modelData.color
                    Text { anchors.centerIn: parent; text: modelData.initial; textFormat: Text.PlainText; color: "#ffffff"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
                }
                ColumnLayout {
                    spacing: 0
                    Text { text: modelData.name + (modelData.me ? "  (you)" : "") + (modelData.server ? "  ·  opened the session" : ""); textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
                    Text { visible: text !== ""; text: modelData.where; textFormat: Text.PlainText; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
                }
                Item { Layout.fillWidth: true }
                HIconButton { visible: modelData.removable; iconName: "win-close"; iconSize: 11; tip: "Remove from the session"; onClicked: dlg.controller.remove(modelData.id) }
            }
        }
        Info { visible: dlg.controller && dlg.controller.waitingSounds > 0; text: "Receiving " + (dlg.controller ? dlg.controller.waitingSounds : 0) + " sounds…" }
        Head { text: "Messages" }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 120
            radius: 7
            color: Theme.field
            border.width: 1
            border.color: Theme.border
            HListView {
                id: talk
                anchors.fill: parent
                anchors.margins: 8
                clip: true
                spacing: 3
                model: dlg.controller ? dlg.controller.messages : []
                onCountChanged: Qt.callLater(positionViewAtEnd)
                delegate: Text {
                    required property var modelData
                    width: talk.width - 12
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    text: modelData.who !== "" ? modelData.who + ": " + modelData.text : modelData.text
                    color: modelData.who !== "" ? Theme.text : Theme.textDim
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize
                }
            }
        }
        HTextField { Layout.fillWidth: true; placeholderText: "Write to everybody"; maximumLength: 500; onAccepted: { dlg.controller.say(text); text = "" } }
    }

    buttons: [
        HButton { flat: true; text: "Options…"; onClicked: Plugins.optionsRequested("HalfstarSessions") },
        Item { Layout.fillWidth: true },
        HButton { visible: dlg.active || dlg.state === "connecting"; text: dlg.state === "hosting" ? "Close the session" : dlg.state === "connecting" ? "Cancel" : "Leave"; tip: "Everybody keeps a copy of the project"; onClicked: dlg.controller.leave() },
        HButton { primary: dlg.active; text: "Done"; tip: dlg.active ? "Closes this window, the session goes on" : ""; onClicked: dlg.close() }
    ]
}
