// "Buy me a coffee": shown at startup until turned off
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    width: 440
    title: ""

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 120
        radius: 12
        color: Theme.accent
        Canvas {
            anchors.fill: parent
            onPaint: {
                const g = getContext("2d")
                g.reset()
                const cx = width / 2, cy = height / 2 + 6
                g.fillStyle = "#f8f5f0"
                g.beginPath()
                g.moveTo(cx - 26, cy - 18); g.lineTo(cx + 26, cy - 18)
                g.bezierCurveTo(cx + 26, cy + 14, cx + 14, cy + 26, cx, cy + 26)
                g.bezierCurveTo(cx - 14, cy + 26, cx - 26, cy + 14, cx - 26, cy - 18)
                g.fill()
                g.strokeStyle = "#f8f5f0"; g.lineWidth = 6
                g.beginPath(); g.arc(cx + 27, cy - 1, 11, -1.2, 1.4); g.stroke()
                g.strokeStyle = "rgba(248,245,240,0.8)"; g.lineWidth = 3; g.lineCap = "round"
                for (let i = -1; i <= 1; ++i) {
                    const x = cx + i * 13
                    g.beginPath(); g.moveTo(x, cy - 26); g.bezierCurveTo(x - 6, cy - 34, x + 6, cy - 40, x, cy - 48); g.stroke()
                }
            }
        }
    }
    Text {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        text: "Enjoying Halfstar Studio?"
        color: Theme.text
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize + 5
        font.weight: Font.DemiBold
    }
    Text {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: "Halfstar Studio is free and open source, made by an independent developer. If it helps you make music, you can buy me a coffee through GitHub Sponsors: it keeps new features and updates coming."
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }
    HButton {
        Layout.fillWidth: true
        implicitHeight: 36
        primary: true
        text: "Buy me a coffee"
        onClicked: { Studio.openUrl("https://github.com/sponsors/oscar-soirey"); dlg.close() }
    }

    buttons: [
        HCheckBox { text: "Don’t show this again"; onToggled: Prefs.setValue("ui/showSponsor", !checked) },
        Item { Layout.fillWidth: true },
        HButton { text: "Maybe later"; onClicked: dlg.close() }
    ]
}
