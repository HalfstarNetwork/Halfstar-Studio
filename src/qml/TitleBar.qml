// Custom title bar (IntelliJ new UI): logo, menus, project switcher,
// transport in the middle, search / settings and the window buttons.
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Rectangle {
    id: bar
    property var window
    property alias logoButton: logo
    property alias minimizeButton: minBtn
    property alias maximizeButton: maxBtn
    property alias closeButton: closeBtn
    property alias accountMenu: accountMenu
    property list<Item> interactive
    // Panels known to the window (for the Window menu)
    property var workspace
    signal homeClicked()
    signal searchClicked()

    height: 46
    color: Theme.window
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }

    // In a narrow window, what can be found elsewhere leaves first: the buttons of the window always stay.
    // spare: what is left once the essential has its place (an item that is hidden keeps its implicitWidth)
    readonly property real spare: width - (logo.implicitWidth + menus.implicitWidth + 108 + 3 * 40 + 118 + bpmField.implicitWidth + 46 + 3 * 36 + minBtn.implicitWidth * 3 + 95 + (microphone ? 124 : 0))
    readonly property bool microphone: Studio.recordArmed && Studio.hasInput      // its level, and hearing it
    readonly property bool showPosition: spare >= 0
    readonly property bool showProject: spare >= -118
    readonly property bool showInput: microphone && spare >= -226
    readonly property bool showSearch: spare >= (microphone ? -310 : -226)
    readonly property bool showMetronome: spare >= 40
    readonly property bool showMeter: spare >= 44 + meterButton.implicitWidth
    readonly property bool showCapture: spare >= 84 + meterButton.implicitWidth
    readonly property bool showTap: spare >= 88 + meterButton.implicitWidth + tapButton.implicitWidth
    readonly property bool showLevels: spare >= 158 + meterButton.implicitWidth + tapButton.implicitWidth
    // The name of the project takes what is left
    readonly property real titleRoom: 60 + Math.max(0, spare - (showLevels ? 170 + meterButton.implicitWidth + tapButton.implicitWidth : showTap ? 100 + meterButton.implicitWidth + tapButton.implicitWidth
                                                                : showCapture ? 96 + meterButton.implicitWidth : showMeter ? 56 + meterButton.implicitWidth : showMetronome ? 52 : 12))

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        spacing: 2

        HIconButton {
            id: logo
            implicitWidth: 34
            tip: Shortcuts.withKey("Projects", Shortcuts.keys.projects) + "\nYour projects, and new ones from templates"
            contentItem: Item {
                Image { anchors.centerIn: parent; source: "qrc:/icons/halfstar.png"; width: 26; height: 26; sourceSize: Qt.size(78, 78); smooth: true; mipmap: true }
            }
            onClicked: bar.homeClicked()
        }

        MainMenuBar {
            id: menus
            Layout.alignment: Qt.AlignVCenter
            workspace: bar.workspace
            onHomeRequested: bar.homeClicked()
            onSearchRequested: bar.searchClicked()
        }

        Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 20; Layout.leftMargin: 6; Layout.rightMargin: 6; color: Theme.border }

        // Project switcher: name of the open project; click for recent projects
        T.AbstractButton {
            id: projectButton
            implicitHeight: 30
            visible: bar.showProject
            implicitWidth: projectRow.implicitWidth + 20
            hoverEnabled: true
            contentItem: Row {
                id: projectRow
                spacing: 6
                leftPadding: 10
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, bar.titleRoom)
                    elide: Text.ElideRight
                    text: (Studio.projectTitle || "Untitled") + (Studio.modified ? "  •" : "")
                    font.family: Theme.fontFamily
                    font.pointSize: Theme.fontSize
                    font.weight: Font.DemiBold
                    color: Theme.text
                }
                Icon { anchors.verticalCenter: parent.verticalCenter; name: "down"; size: 11; color: Theme.textDim }
            }
            background: Rectangle { radius: 7; color: projectButton.down || recentMenu.visible ? Theme.controlHover : projectButton.hovered ? Theme.hover : "transparent" }
            Tip { text: "Project\nRecent projects, a new one, or the information of this one"; on: projectButton.hovered && !recentMenu.visible }
            onClicked: { recentMenu.refresh(); recentMenu.popup(projectButton, 0, projectButton.height + 4) }
            HMenu {
                id: recentMenu
                property var items: []
                function refresh() { items = Studio.recentProjects(8) }
                Instantiator {
                    model: recentMenu.items
                    delegate: HMenuItem {
                        text: modelData.title
                        onTriggered: Studio.openProject(modelData.path)
                    }
                    onObjectAdded: (index, object) => recentMenu.insertItem(index, object)
                    onObjectRemoved: (index, object) => recentMenu.removeItem(object)
                }
                HMenuSeparator {}
                HMenuItem { text: "New project…"; onTriggered: Studio.newProjectRequested() }
                HMenuItem { text: "All projects…"; onTriggered: bar.homeClicked() }
                HMenuItem { text: "Project info…"; onTriggered: Studio.editProjectInfo("") }
            }
        }

        Item { Layout.fillWidth: true }

        // Transport
        RowLayout {
            spacing: 4
            HIconButton { filled: true; implicitWidth: 36; iconName: "stop"; tip: Shortcuts.withKey("Stop", Shortcuts.keys.stop) + "\nPress twice to go back to the start of the loop"; onClicked: Studio.stop() }
            HIconButton { filled: true; implicitWidth: 36; iconName: Studio.playing ? "stop" : "play"; checkable: true; checked: Studio.playing; tip: Shortcuts.withKey("Play / Pause", Shortcuts.keys.play); onClicked: Studio.togglePlay() }
            HIconButton {
                filled: true; implicitWidth: 36; checkable: true; checked: Studio.recordArmed
                tip: Shortcuts.withKey("Record", Shortcuts.keys.record) + "\nPress it, then Play: records the microphone on the selected audio track, or your MIDI keyboard on an instrument"
                contentItem: Item { Rectangle { anchors.centerIn: parent; width: 10; height: 10; radius: 5; color: Studio.recordArmed ? "#ff453a" : Theme.text } }
                onClicked: Studio.setRecordArmed(!Studio.recordArmed)
            }
            HIconButton { visible: bar.showCapture; filled: true; implicitWidth: 36; iconName: "capture"; tip: Shortcuts.withKey("Capture", Shortcuts.keys.capture) + "\nTurns what you just played on the selected instrument into a clip, even if you were not recording"; onClicked: Studio.capture() }
            // While recording is armed: how loud the microphone is, and hearing it
            Rectangle {
                visible: bar.showInput
                Layout.leftMargin: 6
                implicitWidth: 74
                implicitHeight: 6
                radius: 3
                color: Theme.field
                // From -48 dB; the last part is too loud
                readonly property real shown: Studio.inputLevel > 0 ? Math.max(0, 1 + 20 * Math.log(Studio.inputLevel) / Math.LN10 / 48) : 0
                Rectangle { width: parent.width * parent.shown; height: parent.height; radius: 3; color: Studio.inputTooLoud ? "#ff453a" : parent.shown > 0.875 ? "#ffb224" : "#30b566" }
                HoverHandler { id: overInput }
                Tip { on: overInput.hovered; text: Studio.inputTooLoud ? "Microphone\nToo loud, it will crackle: turn it down on your sound card, or step back" : "Microphone\nThe loudest parts should reach orange, never red" }
            }
            HIconButton {
                visible: bar.microphone
                filled: true; implicitWidth: 36; iconName: "headphones"; checkable: true; checked: Studio.monitoring
                tip: "Hear yourself\nThe microphone goes through the effects of the track. With headphones only: speakers would howl" + (Studio.monitoring ? ". Delay: " + Studio.monitorDelay() : "")
                onClicked: Studio.monitoring = !Studio.monitoring
            }
            Rectangle {
                visible: bar.showPosition
                Layout.leftMargin: 6
                implicitWidth: 108
                implicitHeight: 30
                radius: Looks.glass ? height / 2 : 7
                color: Theme.field
                border.width: 1
                border.color: Theme.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.12)
                HoverHandler { id: posHover }
                Tip { text: "Position\nBar : beat : step"; on: posHover.hovered }
                Text {
                    anchors.centerIn: parent
                    text: Studio.countingIn ? "count-in" : Studio.position
                    font.family: Theme.monoFamily
                    font.pointSize: Theme.fontSize + 0.5
                    color: Theme.text
                }
            }
            BpmField { id: bpmField; Layout.leftMargin: 2 }
            HButton {
                id: meterButton
                visible: bar.showMeter
                text: Studio.meter
                flat: true
                tip: "Time signature\nHow many beats there are in a bar: 4/4 for most songs, 3/4 for a waltz, 6/8 for a ballad that sways"
                onClicked: meters.popup()
                HMenu {
                    id: meters
                    Instantiator {
                        model: [[4, 4], [3, 4], [6, 8], [2, 4], [5, 4], [6, 4], [7, 4], [5, 8], [7, 8], [9, 8], [12, 8]]
                        delegate: T.Action {
                            required property var modelData
                            text: modelData[0] + "/" + modelData[1]
                            checkable: true
                            checked: Studio.meter === text
                            onTriggered: Studio.setMeter(modelData[0], modelData[1])
                        }
                        onObjectAdded: (i, action) => meters.insertAction(i, action)
                        onObjectRemoved: (i, action) => meters.removeAction(action)
                    }
                }
            }
            HButton { id: tapButton; visible: bar.showTap; text: "Tap"; flat: true; onClicked: Studio.tapTempo(); tip: Shortcuts.withKey("Tap tempo", Shortcuts.keys.tap) + "\nClick in time with the music to find its tempo" }
            HIconButton { Layout.leftMargin: 6; filled: true; implicitWidth: 36; iconName: "loop"; checkable: true; checked: Studio.looping; tip: Shortcuts.withKey("Loop", Shortcuts.keys.loop) + "\nRepeats the section over and over. Off: plays the whole song"; onClicked: Studio.setLooping(!Studio.looping) }
            HIconButton { visible: bar.showMetronome; filled: true; implicitWidth: 36; iconName: "metronome"; checkable: true; checked: Studio.metronome; tip: Shortcuts.withKey("Metronome", Shortcuts.keys.metronome) + "\nA click on every beat, never exported"; onClicked: Studio.setMetronome(!Studio.metronome) }
            LevelMeter { visible: bar.showLevels; Layout.leftMargin: 6; implicitWidth: 60; implicitHeight: 8; levelL: Studio.levelLeft; levelR: Studio.levelRight }
        }

        Item { Layout.fillWidth: true }

        HIconButton { visible: bar.showSearch; iconName: "search"; tip: Shortcuts.withKey("Search", Shortcuts.keys.palette) + "\nFind any command, panel or track by name"; onClicked: bar.searchClicked() }
        HIconButton { iconName: "gear"; tip: Shortcuts.withKey("Settings", Shortcuts.keys.settings) + "\nAudio device, appearance, folders and the options of the plugins"; onClicked: Studio.showSettings() }
        HIconButton {
            id: account
            tip: accountMenu.visible ? "" : Account.connected ? Account.name + "\nYour Halfstar account" : "Halfstar account\nSign in to see your name and your picture here. Optional"
            contentItem: Item { AccountPicture { anchors.centerIn: parent; size: 22 } }
            onClicked: accountMenu.visible ? accountMenu.close() : accountMenu.open()
            AccountMenu { id: accountMenu; x: account.width - width; y: account.height + 6 }
        }
        Item { width: 6 }

        // Window buttons
        CaptionButton { id: minBtn; iconName: "win-minimize"; tip: "Minimize"; onClicked: Studio.minimizeWindow(bar.window) }
        CaptionButton {
            id: maxBtn
            tip: bar.window && bar.window.visibility === 4 ? "Restore" : "Maximize"
            iconName: bar.window && bar.window.visibility === 4 /* Maximized */ ? "win-restore" : "win-maximize"
            onClicked: Studio.toggleMaximized(bar.window)
        }
        CaptionButton { id: closeBtn; iconName: "win-close"; danger: true; tip: "Close"; onClicked: bar.window.close() }
    }
}
