// The text of the lyrics. On its left, when each line is sung; on its right, its syllables and rhymes
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core
import Halfstar.Lyrics

Item {
    id: editor
    signal timeFrom(int line)
    signal rhymesHidden()
    property bool showRhymes: true
    readonly property int timeWidth: 64
    readonly property int infoWidth: 76

    function focusText() { area.forceActiveFocus() }
    function addPart(name) {
        // At the beginning of the line of the cursor, or below it when it has words
        const text = area.text
        let at = text.lastIndexOf("\n", area.cursorPosition - 1) + 1
        let end = text.indexOf("\n", at)
        if (end < 0) end = text.length
        const free = text.slice(at, end).trim() === ""
        const heading = "[" + name + "]\n"
        if (!free) at = end
        const before = free ? (at > 0 && text[at - 2] !== "\n" ? "\n" : "") : "\n\n"
        area.insert(at, before + heading)
        area.cursorPosition = at + before.length + heading.length
        area.forceActiveFocus()
    }
    // Takes a text that came from elsewhere, and changes only what is different: the cursor stays
    function take(text) {
        const was = area.text
        if (was === text) return
        let a = 0, b = 0
        while (a < was.length && a < text.length && was[a] === text[a]) ++a
        while (b < was.length - a && b < text.length - a && was[was.length - 1 - b] === text[text.length - 1 - b]) ++b
        area.taking = true
        area.remove(a, was.length - b)
        area.insert(a, text.slice(a, text.length - b))
        area.taking = false
    }

    Connections { target: Lyrics; function onTextReplaced() { editor.take(Lyrics.text) } }

    HFlickable {
        id: view
        anchors.fill: parent
        anchors.rightMargin: finder.visible ? finder.width : 0
        contentWidth: width
        contentHeight: Math.max(height, area.height + 40)
        T.ScrollBar.vertical: HScrollBar {}

        function show(y, h) {
            if (y < contentY + 10) contentY = Math.max(0, y - 10)
            else if (y + h > contentY + height - 10) contentY = Math.min(contentHeight - height, y + h - height + 10)
        }

        // A click beside the words goes on writing
        MouseArea { width: view.width; height: view.contentHeight; onPressed: { area.forceActiveFocus(); area.cursorPosition = area.positionAt(mouseX - page.x - area.x, mouseY - area.y) } }

        Item {
            id: page
            width: Math.min(view.width - 24, 820)
            x: Math.max(12, (view.width - width) / 2)
            height: view.contentHeight

            // What is being sung, and the line of the cursor
            Rectangle {
                readonly property rect at: { area.layout; return Lyrics.current >= 0 && Lyrics.current < lines.count ? editor.placeOf(Lyrics.current) : Qt.rect(0, 0, 0, 0) }
                visible: Lyrics.current >= 0
                x: editor.timeWidth - 6; y: area.y + at.y; width: page.width - x; height: at.height
                radius: 5
                color: Theme.accentSoft
            }

            T.TextArea {
                id: area
                property bool taking: true       // what changes does not come from the keyboard
                property int layout: 0          // the lines moved
                x: editor.timeWidth
                y: 16
                width: page.width - editor.timeWidth - editor.infoWidth
                padding: 0
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                persistentSelection: true
                color: Theme.text
                selectionColor: Theme.accent
                selectedTextColor: "#ffffff"
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize + 4
                background: null
                onTextChanged: { if (!taking) Lyrics.edit(text); layout++ }
                onContentSizeChanged: layout++
                onWidthChanged: layout++
                onCursorRectangleChanged: if (activeFocus) view.show(y + cursorRectangle.y, cursorRectangle.height)
                onActiveFocusChanged: if (!activeFocus) Lyrics.finish()
                // One history for the whole application: a line that was timed is not lost by the undo of the text
                Keys.onPressed: (e) => {
                    if (e.matches(StandardKey.Undo)) { Studio.undo(); e.accepted = true }
                    else if (e.matches(StandardKey.Redo)) { Studio.redo(); e.accepted = true }
                }
                Component.onCompleted: { editor.take(Lyrics.text); taking = true; Lyrics.attach(textDocument); taking = false; layout++ }
                Component.onDestruction: { taking = true; Lyrics.attach(null) }
                TapHandler { acceptedButtons: Qt.RightButton; onTapped: textMenu.popup() }
                HMenu {
                    id: textMenu
                    HMenuItem { text: "Cut"; enabled: area.selectedText !== ""; onTriggered: area.cut() }
                    HMenuItem { text: "Copy"; enabled: area.selectedText !== ""; onTriggered: area.copy() }
                    HMenuItem { text: "Paste"; enabled: area.canPaste; onTriggered: area.paste() }
                    HMenuSeparator {}
                    HMenuItem { text: "Select all"; onTriggered: area.selectAll() }
                }
            }

            Repeater {
                id: lines
                model: Lyrics
                delegate: Item {
                    id: line
                    readonly property rect at: { area.layout; return editor.placeFrom(model.first) }
                    readonly property bool sung: !model.heading && model.words.trim() !== ""
                    y: area.y + at.y
                    width: page.width
                    height: at.height

                    Rectangle {
                        visible: line.sung || model.hasTime
                        anchors.verticalCenter: parent.verticalCenter
                        width: editor.timeWidth - 14
                        height: 20
                        radius: 5
                        color: timeMouse.containsMouse ? Theme.controlHover : model.hasTime ? Theme.control : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: model.hasTime ? model.place : timeMouse.containsMouse ? "+" : "·"
                            color: index === Lyrics.current ? Theme.accent : model.hasTime ? Theme.text : Theme.textDim
                            font.family: Theme.fontFamily
                            font.pointSize: Theme.fontSize - 1
                        }
                        MouseArea {
                            id: timeMouse
                            property real turned: 0
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: (e) => { if (e.button === Qt.RightButton) timeMenu.popup(); else if (model.hasTime) Lyrics.goTo(index); else Lyrics.placeAtPlayhead(index) }
                            onWheel: (e) => {
                                if (!model.hasTime) { e.accepted = false; return }
                                turned += e.angleDelta.y / 120
                                const steps = Math.trunc(turned)
                                if (steps !== 0) { turned -= steps; Lyrics.nudge(index, steps) }
                            }
                        }
                        Tip {
                            on: timeMouse.containsMouse
                            text: model.hasTime ? "Bar " + model.place + "\nClick to go there, turn the wheel to move the line, right-click for more"
                                                : "Not timed yet\nClick to begin this line where the song is"
                        }
                        HMenu {
                            id: timeMenu
                            HMenuItem { text: "Begin where the song is"; onTriggered: Lyrics.placeAtPlayhead(index) }
                            HMenuItem { text: "Time the lines from here"; enabled: line.sung; onTriggered: editor.timeFrom(index) }
                            HMenuSeparator {}
                            HMenuItem { text: "Forget its time"; enabled: model.hasTime; onTriggered: Lyrics.clearTime(index, false) }
                            HMenuItem { text: "Forget the times from here"; onTriggered: Lyrics.clearTime(index, true) }
                        }
                    }
                    Row {
                        visible: line.sung
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 10
                        Text {
                            id: count
                            width: 24
                            horizontalAlignment: Text.AlignRight
                            anchors.verticalCenter: parent.verticalCenter
                            text: model.syllables
                            color: Theme.textDim
                            font.family: Theme.fontFamily
                            font.pointSize: Theme.fontSize
                            HoverHandler { id: countHover }
                            Tip { text: "Syllables\nLines of the same length are easier to sing on the same melody"; on: countHover.hovered }
                        }
                        Rectangle {
                            width: 20; height: 20; radius: 10
                            color: model.rhyme === "" ? "transparent" : Qt.rgba(model.rhymeColor.r, model.rhymeColor.g, model.rhymeColor.b, 0.2)
                            Text { anchors.centerIn: parent; text: model.rhyme; color: model.rhyme === "" ? Theme.textDim : model.rhymeColor; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1; font.weight: Font.DemiBold }
                            HoverHandler { id: rhymeHover }
                            Tip { text: model.rhyme === "" ? "" : "Rhyme " + model.rhyme + "\nThe lines of the verse with this letter end with the same sound"; on: rhymeHover.hovered && model.rhyme !== "" }
                        }
                    }
                }
            }
        }
    }

    function placeFrom(first) {
        if (first > area.length) return Qt.rect(0, 0, 0, 0)
        const r = area.positionToRectangle(first)
        return Qt.rect(0, r.y, 0, r.height)
    }
    function placeOf(line) { return lines.itemAt(line) ? lines.itemAt(line).at : Qt.rect(0, 0, 0, 0) }

    LyricsRhymes {
        id: finder
        visible: editor.showRhymes && editor.width > 640 && !Lyrics.empty
        anchors.right: parent.right
        height: parent.height
        onCloseRequested: editor.rhymesHidden()
        onChosen: (word) => editor.write(word)
    }
    // Once the cursor rests
    Timer { id: rest; interval: 200; onTriggered: finder.word = Lyrics.wordToRhyme(area.cursorPosition) }
    Connections { target: area; function onCursorPositionChanged() { if (area.activeFocus) rest.restart() } }

    // A rhyme takes the place of what is selected, of the word it was found for or whose first letters are there
    function write(word) {
        area.forceActiveFocus()
        if (area.selectedText !== "") area.remove(area.selectionStart, area.selectionEnd)
        const text = area.text, letter = c => c !== undefined && /[\p{L}'’]/u.test(c)
        let from = area.cursorPosition, to = from
        while (from > 0 && letter(text[from - 1])) --from
        while (letter(text[to])) ++to
        const there = text.slice(from, to).toLowerCase()
        if (there !== "" && (there === finder.word.toLowerCase() || word.toLowerCase().startsWith(there))) area.remove(from, to)
        else { from = area.cursorPosition; if (letter(text[from - 1])) word = " " + word }
        area.insert(from, word)
        area.cursorPosition = from + word.length
    }

    Column {
        anchors.centerIn: parent
        visible: Lyrics.empty && area.text === "" && !area.activeFocus
        spacing: 14
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            horizontalAlignment: Text.AlignHCenter
            text: "Write the words of your song here, one line at a time.\nA line such as [Chorus] names a part."
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8
            HButton { primary: true; text: "Start writing"; onClicked: editor.focusText() }
            HButton { visible: Lyrics.hasSections; text: "Start from the sections of the song"; onClicked: { Lyrics.startFromSections(); editor.focusText() } }
            HButton { text: "Open…"; onClicked: Lyrics.importFile() }
        }
    }
}
