// Words that rhyme, beside the text: a click writes one where the cursor is
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core
import Halfstar.Lyrics

Rectangle {
    id: rhymes
    property string word                // to rhyme with
    property int syllables: 0
    property var found: []
    signal chosen(string word)
    signal closeRequested()
    implicitWidth: 250
    color: Theme.panelAlt

    function look() { found = visible && word !== "" ? Lyrics.rhymes(word, syllables) : [] }
    onWordChanged: { if (!field.activeFocus) field.text = word; look() }
    onSyllablesChanged: look()
    onVisibleChanged: look()
    Connections { target: Lyrics; function onLanguageChanged() { rhymes.look() } }

    Rectangle { width: 1; height: parent.height; color: Theme.border }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            Text { Layout.fillWidth: true; text: "Rhymes with"; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; font.weight: Font.DemiBold }
            HIconButton { iconName: "win-close"; iconSize: 12; implicitWidth: 24; implicitHeight: 24; tip: "Hide the rhymes"; onClicked: rhymes.closeRequested() }
        }
        HTextField { id: field; Layout.fillWidth: true; placeholderText: "Any word"; onTextEdited: rhymes.word = text.trim() }
        Row {
            spacing: 4
            Repeater {
                model: ["All", "1", "2", "3", "4+"]
                FilterChip { text: modelData; checked: rhymes.syllables === index; onClicked: rhymes.syllables = index; tip: index === 0 ? "Words of any length" : modelData + (index === 1 ? " syllable" : " syllables") }
            }
        }
        HFlickable {
            id: view
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: words.height
            T.ScrollBar.vertical: HScrollBar {}
            Column {
                id: words
                width: view.width - 10
                spacing: 10
                Repeater {
                    model: [false, true]
                    Column {
                        id: group
                        readonly property bool close: modelData
                        readonly property var list: rhymes.found.filter(r => r.close === close)
                        width: words.width
                        spacing: 6
                        visible: list.length > 0
                        ToolLabel { visible: group.close; text: "Nearly" }
                        Flow {
                            width: parent.width
                            spacing: 4
                            Repeater {
                                model: group.list
                                FilterChip { text: modelData.word; onClicked: rhymes.chosen(modelData.word) }
                            }
                        }
                    }
                }
            }
            Text {
                visible: rhymes.found.length === 0
                width: view.width
                wrapMode: Text.WordWrap
                text: !Lyrics.findsRhymes ? "Rhymes are found in English and in French. Choose the language above."
                    : rhymes.word === "" ? "Put the cursor on a word, or write the next line: its rhymes come here."
                    : "Nothing rhymes with it" + (rhymes.syllables ? " with this number of syllables." : ".")
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize
            }
        }
    }
}
