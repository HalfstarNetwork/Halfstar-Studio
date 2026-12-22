// Voice: the notes that are sung in the selected recording
import QtQuick
import QtQuick.Layouts
import Halfstar.Core
import Halfstar.Voice

Rectangle {
    color: Theme.panel
    onVisibleChanged: if (visible) view.forceActiveFocus()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Toolbar {
            Layout.fillWidth: true
            Text {
                text: view.name === "" ? "Voice" : view.name
                color: Theme.text
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize + 0.5
                font.weight: Font.DemiBold
                Layout.maximumWidth: 220
                elide: Text.ElideRight
            }
            Item { implicitWidth: 6 }
            HButton { text: "To the keys"; iconName: "piano"; enabled: view.ready; onClicked: view.toKeys(1); tip: "To the keys\nEvery note, or those you picked, goes to the nearest key: of the scale of the project when there is one" }
            HButton { text: "Halfway"; flat: true; enabled: view.ready; onClicked: view.toKeys(0.5); tip: "Halfway\nCloser to the keys, and still sung by somebody" }
            ValueBox { label: "Vibrato"; enabled: view.ready; tip: "Vibrato and slides\n100 % as they were sung, 0 % a steady note"; value: view.vibrato; from: 0; to: 100; defaultValue: 100; suffix: " %"; onEdited: (v, done) => view.setVibrato(v, done) }
            Item { implicitWidth: 4 }
            HButton { text: "As it was sung"; flat: true; enabled: view.moved; onClicked: view.asSung(); tip: "As it was sung\nGives the notes back to the singer" }
            Item { Layout.fillWidth: true }
            Text { visible: view.picked > 0; text: view.picked + (view.picked > 1 ? " notes picked" : " note picked"); color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
            Item { implicitWidth: 6 }
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            VoiceView { id: view; anchors.fill: parent }
            CanvasScrollBar { canvas: view; orientation: Qt.Vertical; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.topMargin: view.topMargin }
            Rectangle { anchors.fill: parent; color: Theme.panel; visible: view.message !== "" }
            Text {
                anchors.centerIn: parent
                width: Math.min(parent.width - 40, 460)
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
                text: view.message
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize
            }
        }
        CanvasFooter { Layout.fillWidth: true; canvas: view }
    }
}
