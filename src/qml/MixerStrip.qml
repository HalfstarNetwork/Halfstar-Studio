// A console strip: colour band, name, pan, fader + meter, readout, Mute / Solo
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: strip
    signal clicked()
    signal touched()
    signal menuRequested()
    signal muteToggled(bool on)
    signal soloToggled(bool on)
    signal foldToggled()
    // Dragging the strip sideways moves the track in the list
    signal reorderMoved(real sceneX)
    signal reorderDropped()
    property bool dragging: false
    readonly property var groupColors: model.groupColors || []
    opacity: dragging ? 0.55 : 1
    width: model.isMaster ? 84 : 76
    color: model.selected ? (Theme.dark ? Qt.lighter(Theme.panel, 1.12) : Qt.darker(Theme.panel, 1.04)) : Theme.panel

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property real pressX: 0
        readonly property string held: strip.dragging ? "grabbing" : model.isMaster ? "" : "grab"
        onHeldChanged: Pointers.use(this, held)
        Component.onCompleted: Pointers.use(this, held)
        property bool later: false      // one of several that are picked: it is known at the end whether they are moved
        onPressed: (m) => {
            pressX = m.x
            const more = m.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)
            later = model.selected && !more
            if (later) strip.touched()
            else strip.clicked()
            if (m.button === Qt.RightButton) { later = false; strip.menuRequested() }
        }
        onPositionChanged: (m) => {
            if (!(m.buttons & Qt.LeftButton) || model.isMaster) return
            if (!strip.dragging && Math.abs(m.x - pressX) > 8) strip.dragging = true
            if (strip.dragging) strip.reorderMoved(mapToItem(null, m.x, 0).x)
        }
        onReleased: { if (strip.dragging) { strip.dragging = false; strip.reorderDropped() } else if (later) strip.clicked() }
        onCanceled: strip.dragging = false
        onDoubleClicked: if (model.isInstrument) tracks.openInstrument(model.trackId)
    }

    // Its colour, under those of the groups it is in
    Column {
        width: parent.width
        Repeater { model: strip.groupColors; Rectangle { width: strip.width; height: index < 2 ? 3 : 0; color: modelData } }
        Rectangle { width: parent.width; height: 4; color: model.isMaster ? Theme.textDim : model.trackColor }
    }
    Rectangle { visible: model.selected; anchors.bottom: parent.bottom; width: parent.width; height: 2; color: Theme.accent }

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: 10
        anchors.bottomMargin: 6
        anchors.leftMargin: 4
        anchors.rightMargin: 4
        spacing: 5

        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: model.name
            elide: Text.ElideRight
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize
            font.weight: Font.DemiBold
            color: Theme.text
        }
        HButton {
            visible: model.isGroup === true
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredHeight: 14
            leftPadding: 7
            rightPadding: 7
            font.pointSize: Theme.fontSize - 2
            text: (model.folded ? "▸ " : "▾ ") + model.kindLabel
            tip: model.folded ? "Unfold\nShows the tracks of this group" : "Fold\nHides the tracks of this group. They are still heard"
            onClicked: strip.foldToggled()
        }
        Text {
            visible: model.isGroup !== true
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: model.kindLabel
            elide: Text.ElideRight
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize - 2
            color: Theme.textDim
        }
        Knob {
            Layout.alignment: Qt.AlignHCenter
            compact: true
            paramId: "tr/" + model.trackId + "/pan"
            label: "Pan"
        }
        Fader {
            id: fader
            Layout.fillWidth: true
            Layout.fillHeight: true
            trackId: model.trackId
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 6
            Layout.rightMargin: 6
            implicitHeight: 18
            radius: 4
            color: Theme.field
            border.width: 1
            border.color: Theme.border
            Text { anchors.centerIn: parent; text: fader.readout; font.family: Theme.monoFamily; font.pointSize: Theme.fontSize - 1.5; color: Theme.text }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 3
            StripToggle { Layout.fillWidth: true; text: "M"; checked: model.muted; onColor: "#ffb340"; onTextColor: "#1d1d1f"; tip: "Mute\nSilences this track"; onToggled: strip.muteToggled(checked) }
            StripToggle { Layout.fillWidth: true; visible: !model.isMaster; text: "S"; checked: model.solo; onColor: Theme.accent; tip: "Solo\nOnly the tracks in solo are heard. Ctrl+click: this one alone"; onToggled: strip.soloToggled(checked) }
        }
        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: model.isMaster ? "Master" : model.number
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize - 2
            color: Theme.textDim
        }
    }
}
