// Pop-up button, macOS style: raised field with accent chevrons, floating list
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.ComboBox {
    id: control
    property string tip
    implicitHeight: 28
    implicitWidth: 160
    font.family: Theme.fontFamily
    font.pointSize: Theme.fontSize
    hoverEnabled: true
    leftPadding: 10
    rightPadding: 34

    contentItem: Text {
        text: control.displayText
        font: control.font
        color: control.enabled ? Theme.text : Theme.textDim
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: Rectangle {
        x: control.width - width - 5
        anchors.verticalCenter: parent.verticalCenter
        width: 18
        height: 18
        radius: Looks.glass ? 9 : 5
        color: Theme.accent
        Canvas {
            anchors.fill: parent
            onPaint: {
                const g = getContext("2d")
                g.reset()
                g.strokeStyle = "#ffffff"
                g.lineWidth = 1.6
                g.lineCap = "round"
                g.lineJoin = "round"
                g.beginPath(); g.moveTo(6, 7.5); g.lineTo(9, 4.8); g.lineTo(12, 7.5); g.stroke()
                g.beginPath(); g.moveTo(6, 10.5); g.lineTo(9, 13.2); g.lineTo(12, 10.5); g.stroke()
            }
        }
    }
    background: Rectangle {
        radius: Looks.glass ? height / 2 : 7
        GlassSheen {}
        ReliefSheen {}
        color: Theme.dark ? (control.hovered ? Qt.lighter(Theme.control, 1.08) : Theme.control) : "#ffffff"
        border.width: 1
        border.color: control.popup.visible ? Theme.accent : (Theme.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.12))
    }
    delegate: T.ItemDelegate {
        width: ListView.view ? ListView.view.width : 0
        height: 26
        highlighted: control.highlightedIndex === index
        contentItem: Text {
            leftPadding: 4
            text: control.textAt(index)   // works for every kind of model (lists, arrays of objects, item models)
            font: control.font
            color: highlighted ? "#ffffff" : Theme.text
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: Looks.glass ? 8 : 5
            color: highlighted ? Theme.accent : "transparent"
        }
    }
    popup: T.Popup {
        y: control.height + 4
        width: Math.max(control.width, 160)
        implicitHeight: Math.min(contentItem.implicitHeight + 10, 360)
        padding: 5
        contentItem: HListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
        }
        background: MenuSurface {}
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 90 } }
    }
    FocusRing {}
    // Enter opens the list, then takes the line. Qt acts when a key goes up: the key that has just opened the list
    // would close it, and the Space that plays the song, whose way down is taken by the shortcut, would open it
    property bool keyDown
    property bool justOpened
    function opens(e) { return e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space }
    Keys.onPressed: (e) => {
        e.accepted = opens(e) && (e.isAutoRepeat || !popup.visible)
        if (!opens(e) || e.isAutoRepeat) return
        keyDown = true
        justOpened = !popup.visible
        if (justOpened) popup.open()
    }
    Keys.onReleased: (e) => {
        e.accepted = opens(e) && (e.isAutoRepeat || justOpened || !keyDown)
        if (opens(e) && !e.isAutoRepeat) keyDown = justOpened = false
    }
    Accessible.name: control.tip.split("\n")[0]
    Accessible.description: control.tip.split("\n").slice(1).join(" ")
    Tip { text: control.tip; on: control.hovered && !control.popup.visible }
}
