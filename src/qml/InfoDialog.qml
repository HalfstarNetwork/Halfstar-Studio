// Getting started and About
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property string body
    width: 560

    Text {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        textFormat: Text.StyledText
        text: dlg.body
        color: Theme.text
        linkColor: Theme.accent
        lineHeight: 1.25
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
        onLinkActivated: (link) => Studio.openUrl(link)
    }
    buttons: [
        Item { Layout.fillWidth: true },
        HButton { primary: true; text: "OK"; onClicked: dlg.close() }
    ]
}
