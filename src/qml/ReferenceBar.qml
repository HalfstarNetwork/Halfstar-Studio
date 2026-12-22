// Master: a finished song to compare the mix with, heard in its place with one click
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

RowLayout {
    spacing: 6
    HButton {
        visible: Reference.name === ""
        text: "Compare with a song…"
        iconName: "wave"
        flat: true
        tip: "Reference\nChoose a finished song you like, and switch between it and your mix. It is never exported"
        onClicked: Reference.choose()
    }
    HButton {
        visible: Reference.name !== ""
        enabled: Reference.ready
        text: !Reference.ready ? "Reading…" : Reference.on ? "Reference" : "My mix"
        checkable: true
        checked: Reference.on
        implicitWidth: 92
        tip: "Mix or reference\nClick to hear " + (Reference.on ? "your mix again" : Reference.name + " in place of your mix")
        onClicked: Reference.on = !Reference.on
    }
    Item {
        visible: Reference.name !== ""
        Layout.fillWidth: true
        implicitHeight: 28
        ReferenceWave { anchors.fill: parent }
        HoverHandler { id: over }
        Tip { text: Reference.name + "\nClick to choose the part you compare with"; on: over.hovered }
    }
    Text {
        visible: Reference.loudness !== ""
        text: Reference.loudness
        color: Theme.textDim
        font.family: Theme.monoFamily
        font.pointSize: Theme.fontSize - 1
    }
    HIconButton {
        visible: Reference.name !== ""
        iconName: "gear"
        tip: "Options of the reference"
        onClicked: options.popup()
        HMenu {
            id: options
            T.Action { text: "As loud as my mix"; checkable: true; checked: Reference.match; onTriggered: Reference.match = checked }
            T.Action { text: "Another song…"; onTriggered: Reference.choose() }
            T.Action { text: "Remove"; onTriggered: Reference.remove() }
        }
    }
    Item { visible: Reference.name === ""; Layout.fillWidth: true }
}
