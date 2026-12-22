// The words in large letters, that follow the song. Also where the lines are timed, with Enter
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core
import Halfstar.Lyrics

Item {
    id: prompter
    property real size: Number(Prefs.value("lyrics/size", 26))
    readonly property int shown: Lyrics.timing ? Lyrics.next : Lyrics.current
    signal done()

    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_Escape) { if (Lyrics.timing) Lyrics.stopTiming(); else done(); e.accepted = true }
        else if (Lyrics.timing && (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Down)) { if (!e.isAutoRepeat) Lyrics.tap(); e.accepted = true }
        else if (Lyrics.timing && (e.key === Qt.Key_Backspace || e.key === Qt.Key_Up)) { if (!e.isAutoRepeat) Lyrics.back(); e.accepted = true }
    }

    HListView {
        id: list
        anchors.fill: parent
        anchors.bottomMargin: bar.visible ? bar.height : 0
        model: Lyrics
        header: Item { width: 1; height: list.height * 0.4 }
        footer: Item { width: 1; height: list.height * 0.5 }
        currentIndex: prompter.shown
        highlightFollowsCurrentItem: true
        highlightRangeMode: ListView.NoHighlightRange
        highlightMoveDuration: 220

        // The line that is sung stays a little above the middle
        function centre(animate) {
            const item = itemAtIndex(prompter.shown)
            if (!item) { if (prompter.shown >= 0) positionViewAtIndex(prompter.shown, ListView.Center); return }
            move.stop()
            const to = item.y + item.height / 2 - height * 0.42
            if (animate) { move.to = to; move.start() } else contentY = to
        }
        NumberAnimation { id: move; target: list; property: "contentY"; duration: 260; easing.type: Easing.OutCubic }
        onHeightChanged: Qt.callLater(centre, false)

        delegate: Item {
            id: line
            readonly property bool now: index === prompter.shown
            readonly property bool waits: !Lyrics.timing && index === Lyrics.next
            width: list.width
            height: words.implicitHeight + (model.heading ? prompter.size * 1.2 : prompter.size * 0.5)
            Text {
                id: words
                anchors.bottom: model.heading ? parent.bottom : undefined
                anchors.bottomMargin: 4
                anchors.verticalCenter: model.heading ? undefined : parent.verticalCenter
                x: 40
                width: parent.width - 80
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: model.words
                textFormat: Text.PlainText
                color: model.heading ? model.partColor : line.now ? Theme.text : Theme.textDim
                opacity: line.now || model.heading ? 1 : line.waits ? 0.85 : 0.5
                font.family: Theme.fontFamily
                font.pointSize: model.heading ? Math.max(9, prompter.size * 0.45) : prompter.size
                font.weight: line.now && !model.heading ? Font.Bold : Font.Medium
                Behavior on opacity { NumberAnimation { duration: 160 } }
            }
            // Beats before it begins, after a silence
            Row {
                visible: line.waits && Lyrics.beatsLeft > 0
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.top
                spacing: 8
                Repeater { model: line.waits ? Lyrics.beatsLeft : 0; Rectangle { width: 9; height: 9; radius: 4.5; color: Theme.accent } }
            }
            MouseArea { anchors.fill: parent; enabled: !Lyrics.timing && model.hasTime; cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor; onClicked: { Lyrics.goTo(index); prompter.forceActiveFocus() } }
        }
    }
    onShownChanged: list.centre(true)
    onSizeChanged: Qt.callLater(list.centre, false)
    onVisibleChanged: if (visible) Qt.callLater(list.centre, false)

    Text {
        anchors.centerIn: parent
        visible: Lyrics.sung === 0
        text: "The words of the song appear here once they are written."
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }

    Rectangle {
        id: bar
        visible: Lyrics.sung > 0 && (Lyrics.timing || Lyrics.timed === 0)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 64
        color: Theme.panelAlt
        Rectangle { width: parent.width; height: 1; color: Theme.border }
        Row {
            anchors.centerIn: parent
            spacing: 12
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Lyrics.timing ? "Press Enter when the line in the middle begins" : "These lines do not follow the song yet"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pointSize: Theme.fontSize
            }
            HButton { visible: !Lyrics.timing; primary: true; text: "Time the lines"; iconName: "clock"; onClicked: { Lyrics.startTiming(-1); prompter.forceActiveFocus() } }
            HButton { visible: Lyrics.timing; primary: true; focusPolicy: Qt.NoFocus; text: "Now"; onClicked: Lyrics.tap(); tip: "Now (Enter)\nThis line begins here" }
            HButton { visible: Lyrics.timing; focusPolicy: Qt.NoFocus; text: "Again"; iconName: "left"; onClicked: Lyrics.back(); tip: "Again (Backspace)\nGoes back one line, and one bar before it" }
            HButton { visible: Lyrics.timing; focusPolicy: Qt.NoFocus; text: "Done"; onClicked: Lyrics.stopTiming(); tip: "Done (Esc)\nKeeps the lines that are timed" }
        }
    }
}
