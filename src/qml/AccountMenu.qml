// The Halfstar account: sign in, see who is signed in, sign out
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

T.Popup {
    id: menu
    width: 290
    padding: 16
    focus: true
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent
    background: MenuSurface {}
    onAboutToShow: Hints.putAway()

    component Line: Text {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }

    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            AccountPicture { size: 44; visible: Account.connected }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Line {
                    text: Account.connected ? Account.name || "Halfstar account" : "Your Halfstar account"
                    color: Theme.text
                    font.pointSize: Theme.fontSize + 1.5
                    font.weight: Font.DemiBold
                    wrapMode: Account.connected ? Text.NoWrap : Text.WordWrap
                    elide: Text.ElideRight
                }
                Line { visible: Account.connected; text: "Signed in to Halfstar" }
            }
        }
        Line {
            visible: !Account.connected
            text: Account.signingIn ? "Finish in your browser: sign in to Halfstar and allow Halfstar Studio, then come back here."
                                    : "Link it to see your name and your picture here. It is optional: everything works without an account."
        }
        Line { visible: !Account.connected && !Account.signingIn && Account.error !== ""; text: Account.error; color: "#e5484d" }
        HButton { Layout.fillWidth: true; implicitHeight: 32; visible: !Account.connected && !Account.signingIn; primary: true; text: "Sign in with Halfstar"; onClicked: Account.signIn() }
        HButton { Layout.fillWidth: true; visible: Account.signingIn; text: "Cancel"; onClicked: Account.cancel() }
        RowLayout {
            visible: Account.connected
            Layout.fillWidth: true
            spacing: 8
            HButton { Layout.fillWidth: true; text: "My profile"; tip: "My profile\nOpens it in your browser"; onClicked: { Account.openProfile(); menu.close() } }
            HButton { Layout.fillWidth: true; text: "Sign out"; tip: "Sign out\nHalfstar Studio forgets your account. Your projects stay as they are"; onClicked: Account.signOut() }
        }
    }
}
