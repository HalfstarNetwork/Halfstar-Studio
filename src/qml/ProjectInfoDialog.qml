// Name, tags, tempo, key and notes of a project (the open one, or one on disk)
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    title: "Project info"
    property string path: ""
    property var info: ({})
    property string error: ""
    signal saved()

    function edit(p) {
        path = p
        info = Studio.projectInfo(p)
        nameField.text = info.title
        tagsField.text = info.tags
        bpmField.text = Number(info.bpm).toFixed(1)
        rootBox.currentIndex = info.root
        scaleBox.currentIndex = info.scale
        notesField.text = info.notes
        error = ""
        open()
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 12
        rowSpacing: 10
        FormLabel { text: "Name" }
        HTextField { id: nameField; Layout.fillWidth: true }
        FormLabel { text: "Tags" }
        HTextField { id: tagsField; Layout.fillWidth: true; placeholderText: "e.g. house, dark, for the EP" }
        FormLabel { text: "Tempo" }
        RowLayout {
            HTextField { id: bpmField; implicitWidth: 90; validator: DoubleValidator { bottom: 40; top: 300; decimals: 1 } }
            Text { text: "BPM"; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
        }
        FormLabel { text: "Key" }
        RowLayout {
            HComboBox { id: rootBox; implicitWidth: 80; model: dlg.info.rootNames || [] }
            HComboBox { id: scaleBox; Layout.fillWidth: true; model: dlg.info.scaleNames || [] }
        }
        FormLabel { text: "Notes"; Layout.alignment: Qt.AlignTop }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 120
            radius: 7
            color: Theme.field
            border.width: 1
            border.color: notesField.activeFocus ? Theme.accent : Theme.border
            T.ScrollView {
                id: notesScroll
                Component.onCompleted: contentItem.interactive = false   // dragging selects text
                WheelScroll { view: notesScroll.contentItem }
                anchors.fill: parent
                anchors.margins: 1
                T.TextArea {
                    id: notesField
                    wrapMode: Text.WordWrap
                    placeholderText: "Lyrics ideas, artist, deadline, mix notes…"
                    placeholderTextColor: Theme.textDim
                    color: Theme.text
                    selectionColor: Theme.accent
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize
                    background: null
                }
            }
        }
    }
    Text { visible: dlg.error !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: dlg.error; color: "#e5484d"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }

    buttons: [
        Item { Layout.fillWidth: true },
        HButton { text: "Cancel"; onClicked: dlg.close() },
        HButton {
            primary: true
            text: "Save"
            onClicked: {
                dlg.error = Studio.saveProjectInfo(dlg.path, nameField.text, tagsField.text, notesField.text,
                                                   Number(bpmField.text) || dlg.info.bpm, rootBox.currentIndex, scaleBox.currentIndex)
                if (dlg.error === "") { dlg.saved(); dlg.close() }
            }
        }
    ]
}
