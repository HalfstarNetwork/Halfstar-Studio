// The master of the song, set for where it goes: how loud, and how near to the tone of finished songs
import QtQuick
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    title: "Finish the song"
    width: 560
    property int place: 0
    readonly property var places: [
        { name: "Streaming", lufs: -14, text: "Spotify, YouTube, Apple Music. They bring every song to about this loudness: louder would only lose its punch." },
        { name: "Loud", lufs: -10, text: "To send to someone, or to play next to the songs of today: loud, and still alive." },
        { name: "Club", lufs: -8, text: "For big speakers and DJs. The hardest, for drums and bass that can take it." }
    ]
    readonly property var done: Mixes.finished
    readonly property bool said: done.error !== undefined
    onOpened: Mixes.forgetFinished()
    component Line: Text {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize
    }

    Line { text: "The whole song is listened to, then the Master gets an EQ and a limiter set for it. Do it when the mix sounds good to you." }
    FormLabel { text: "Where it goes" }
    Row {
        spacing: 6
        Repeater {
            model: dlg.places
            FilterChip { text: modelData.name; checked: dlg.place === index; onClicked: dlg.place = index }
        }
    }
    Line { text: dlg.places[dlg.place].text }
    FormLabel { text: "Tone" }
    RowLayout {
        Layout.fillWidth: true
        spacing: 10
        HSlider {
            id: tone
            Layout.fillWidth: true
            from: 0; to: 1; value: 0.5
            tip: "How far to go towards " + (like.checked ? "the tone of " + Reference.name : "the balance of low and high notes that finished songs share") + ". All the way to the left: the tone is not touched"
        }
        Text {
            Layout.preferredWidth: 74
            text: tone.value < 0.02 ? "As it is" : Math.round(tone.value * 100) + " %"
            color: Theme.text
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize
        }
    }
    HCheckBox {
        id: like
        enabled: Reference.ready
        checked: Reference.ready
        text: Reference.ready ? "Like “" + Reference.name + "”" : "Like a song you know: choose it on the Master, with “Compare with a song…”"
        tip: "The tone of a reference\nThe low and the high notes come nearer to those of this song. Nothing of it is copied into yours"
    }
    Rectangle {
        visible: dlg.said
        Layout.fillWidth: true
        implicitHeight: result.implicitHeight + 24
        radius: 8
        color: Theme.field
        border.width: 1
        border.color: Theme.border
        ColumnLayout {
            id: result
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 12
            spacing: 4
            Line { visible: !!dlg.done.error; color: Theme.text; text: dlg.done.error || "" }
            Line {
                visible: dlg.done.after !== undefined
                color: Theme.text
                font.weight: Font.DemiBold
                text: dlg.done.after === undefined ? "" : "From " + dlg.done.before.toFixed(1) + " to " + dlg.done.after.toFixed(1) + " LUFS, peaks at " + dlg.done.peak.toFixed(1) + " dB"
            }
            Line { visible: !!dlg.done.held; text: "Louder would crush this song, so it stops here. To go further, turn down what is loudest in the mix, often the kick or the bass." }
            Repeater { model: dlg.done.tone || []; Line { text: modelData } }
            Line { visible: dlg.done.after !== undefined && !(dlg.done.tone || []).length; text: "The tone was not touched." }
        }
    }
    buttons: [
        Item { Layout.fillWidth: true },
        HButton { text: "Close"; onClicked: dlg.close() },
        HButton { primary: true; text: dlg.said && !dlg.done.error ? "Do it again" : "Finish"; onClicked: Mixes.finish(dlg.places[dlg.place].lufs, tone.value, like.checked && Reference.ready) }
    ]
}
