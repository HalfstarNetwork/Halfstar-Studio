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
    // The screen of the projects has a bar of its own: nothing of the editor is in it
    property bool home: false
    property bool canReturn: false
    signal returnClicked()
    signal homeClicked()
    signal searchClicked()

    // In a narrow window, what matters least steps back so that the window buttons never leave the
    // screen: first the menus, behind one button, then these, from the last one
    readonly property var extras: [signature, account, searchButton, tapButton, levelMeter]
    readonly property bool listening: Studio.recordArmed && Studio.hasInput
    readonly property int fitting: {
        let left = width - 80       // margins, separator and the space between groups
        for (const item of [logo, menuButton, stopButton, playButton, recordButton, captureButton, positionBox, bpmField, loopButton, metronomeButton, gearButton, minBtn, maxBtn, closeBtn])
            left -= item.implicitWidth + 4
        left -= Math.min(projectButton.implicitWidth, 130)
        if (listening) left -= inputMeter.implicitWidth + monitorButton.implicitWidth + 14
        if (left < 0) return -1
        let n = 0
        for (const item of extras) { left -= item.implicitWidth + 8; if (left < 0) return n; ++n }
        return left >= menus.implicitWidth - menuButton.implicitWidth ? n + 1 : n
    }
    readonly property bool compact: fitting <= extras.length
    property bool menusOpen: false      // the menus, shown in place of the transport
    onCompactChanged: if (!compact) menusOpen = false
    onHomeChanged: menusOpen = false

    height: 46
    color: home ? Theme.panel : Theme.window
    Rectangle { visible: !bar.home; anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
    // goes on with the side of the projects
    Rectangle { visible: bar.home; width: 230; height: parent.height; color: Theme.window; Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border } }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        spacing: 2

        HButton {
            visible: bar.home && bar.canReturn
            Layout.leftMargin: 230
            flat: true
            iconName: "left"
            text: "Back to " + (Studio.projectTitle || "the song")
            tip: "Back to the editor (Esc)\nThe song is as you left it"
            onClicked: bar.returnClicked()
        }
        HIconButton {
            id: logo
            visible: !bar.home
            implicitWidth: 34
            tip: Shortcuts.withKey("Projects", Shortcuts.keys.projects) + "\nYour projects, and new ones from templates"
            contentItem: Item {
                Image { anchors.centerIn: parent; source: "qrc:/icons/halfstar.png"; width: 26; height: 26; sourceSize: Qt.size(78, 78); smooth: true; mipmap: true }
            }
            onClicked: bar.homeClicked()
        }

        HIconButton {
            id: menuButton
            visible: bar.compact && !bar.home
            checkable: true
            checked: bar.menusOpen
            tip: "Menu\nFile, Edit, Window, Tools, Plugins and Help"
            contentItem: Item {
                Column {
                    anchors.centerIn: parent
                    spacing: 3
                    Repeater { model: 3; Rectangle { width: 14; height: 2; radius: 1; color: Theme.text } }
                }
            }
            onClicked: {
                bar.menusOpen = !bar.menusOpen
                if (bar.menusOpen) menus.openFirst()
            }
        }
        MainMenuBar {
            id: menus
            visible: !bar.home && (!bar.compact || bar.menusOpen)
            editing: !bar.home
            onDone: bar.menusOpen = false
            Layout.alignment: Qt.AlignVCenter
            workspace: bar.workspace
            onHomeRequested: bar.homeClicked()
            onSearchRequested: bar.searchClicked()
        }

        Rectangle { visible: !bar.home; Layout.preferredWidth: 1; Layout.preferredHeight: 20; Layout.leftMargin: 6; Layout.rightMargin: 6; color: Theme.border }

        // Project switcher: name of the open project; click for recent projects
        T.AbstractButton {
            id: projectButton
            visible: !bar.menusOpen && !bar.home
            Layout.fillWidth: true
            Layout.minimumWidth: 60
            Layout.maximumWidth: implicitWidth
            implicitHeight: 30
            implicitWidth: Math.ceil(projectName.implicitWidth) + 48
            hoverEnabled: true
            contentItem: Row {
                id: projectRow
                spacing: 6
                leftPadding: 10
                Text {
                    id: projectName
                    width: Math.min(implicitWidth, projectButton.width - 47)
                    elide: Text.ElideRight
                    anchors.verticalCenter: parent.verticalCenter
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
            visible: !bar.menusOpen && !bar.home
            spacing: 4
            HIconButton { id: stopButton; filled: true; implicitWidth: 36; iconName: "stop"; tip: Shortcuts.withKey("Stop", Shortcuts.keys.stop) + "\nPress twice to go back to the start of the loop"; onClicked: Studio.stop() }
            HIconButton { id: playButton; filled: true; implicitWidth: 36; iconName: Studio.playing ? "stop" : "play"; checkable: true; checked: Studio.playing; tip: Shortcuts.withKey("Play / Pause", Shortcuts.keys.play); onClicked: Studio.togglePlay(); GuideRing { name: "play"; anchors.margins: -3 } }
            HIconButton {
                id: recordButton
                filled: true; implicitWidth: 36; checkable: true; checked: Studio.recordArmed
                tip: Shortcuts.withKey("Record", Shortcuts.keys.record) + "\nPress it, then Play: records what you play on the selected instrument, or the microphone on an audio track. Right-click: the timing of the notes, and more"
                contentItem: Item {
                    Icon { visible: Looks.relief; anchors.centerIn: parent; name: "record"; color: Studio.recordArmed ? Theme.accent : Theme.text }
                    Rectangle { visible: !Looks.relief; anchors.centerIn: parent; width: 10; height: 10; radius: 5; color: Studio.recordArmed ? "#ff453a" : Theme.text }
                    // between two bars: only the loop section
                    Repeater { model: Studio.punch ? [-9, 7] : []; Rectangle { x: parent.width / 2 + modelData; anchors.verticalCenter: parent.verticalCenter; width: 2; height: 14; radius: 1; color: Studio.recordArmed ? "#ff453a" : Theme.text } }
                }
                onClicked: Studio.setRecordArmed(!Studio.recordArmed)
                MouseArea { anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: recordMenu.popup(recordButton, 0, recordButton.height + 10) }
                HMenu {
                    id: recordMenu
                    component TimingChoice: HMenuItem {
                        property int grid
                        checkable: true
                        checked: Studio.noteGrid === grid
                        onTriggered: Studio.setNoteTiming(grid, Studio.noteHalfway)
                    }
                    component RepeatChoice: HMenuItem {
                        property int ticks
                        checkable: true
                        checked: Studio.noteRepeat === ticks
                        onTriggered: Studio.noteRepeat = ticks
                    }
                    HMenu {
                        title: "Timing of the notes"
                        TimingChoice { text: "As I play them"; grid: 0 }
                        HMenuSeparator {}
                        TimingChoice { text: "To sixteenths"; grid: 24 }
                        TimingChoice { text: "To sixteenth triplets"; grid: 16 }
                        TimingChoice { text: "To eighths"; grid: 48 }
                        TimingChoice { text: "To eighth triplets"; grid: 32 }
                        TimingChoice { text: "To beats"; grid: 96 }
                        HMenuSeparator {}
                        HMenuItem { text: "Only halfway (keeps your feel)"; enabled: Studio.noteGrid > 0; checkable: true; checked: Studio.noteHalfway; onTriggered: Studio.setNoteTiming(Studio.noteGrid, !Studio.noteHalfway) }
                    }
                    HMenu {
                        title: "Playing by hand"
                        HMenu {
                            title: "Repeat while a key is held"
                            RepeatChoice { text: "Off"; ticks: 0 }
                            HMenuSeparator {}
                            RepeatChoice { text: "Eighths"; ticks: 48 }
                            RepeatChoice { text: "Eighth triplets"; ticks: 32 }
                            RepeatChoice { text: "Sixteenths"; ticks: 24 }
                            RepeatChoice { text: "Sixteenth triplets"; ticks: 16 }
                            RepeatChoice { text: "Thirty-seconds"; ticks: 12 }
                        }
                        HMenuItem { text: "Only notes of the scale"; checkable: true; checked: Studio.playInScale; onTriggered: Studio.playInScale = !Studio.playInScale }
                        HMenuSeparator {}
                        T.Action { text: Shortcuts.withKey("Letters: an octave lower", Shortcuts.keys.octaveDown); enabled: Studio.keyOctave > -3; onTriggered: Studio.shiftKeys(-1) }
                        T.Action { text: Shortcuts.withKey("Letters: an octave higher", Shortcuts.keys.octaveUp); enabled: Studio.keyOctave < 3; onTriggered: Studio.shiftKeys(1) }
                    }
                    T.Action { text: "Record the microphone"; enabled: !Studio.playing; onTriggered: Studio.recordVoice() }
                    HMenuSeparator {}
                    T.Action { text: "Record only the loop section"; checkable: true; checked: Studio.punch; onTriggered: Studio.punch = !Studio.punch }
                    HMenuSeparator {}
                    T.Action { text: "Hear 1 bar before"; enabled: Studio.punch; checkable: true; checked: Studio.punchBars === 1; onTriggered: Studio.punchBars = 1 }
                    T.Action { text: "Hear 2 bars before"; enabled: Studio.punch; checkable: true; checked: Studio.punchBars === 2; onTriggered: Studio.punchBars = 2 }
                    T.Action { text: "Hear 4 bars before"; enabled: Studio.punch; checkable: true; checked: Studio.punchBars === 4; onTriggered: Studio.punchBars = 4 }
                }
            }
            HIconButton { id: captureButton; filled: true; implicitWidth: 36; iconName: "capture"; tip: Shortcuts.withKey("Capture", Shortcuts.keys.capture) + "\nTurns what you just played on the selected instrument into a clip, even if you were not recording"; onClicked: Studio.capture() }
            // While recording is armed: how loud the microphone is, and hearing it
            Rectangle {
                id: inputMeter
                visible: bar.listening && bar.fitting >= 0
                Layout.leftMargin: 6
                implicitWidth: 74
                implicitHeight: 6
                radius: 3
                color: Theme.field
                // From -48 dB; the last part is too loud
                readonly property real shown: Studio.inputLevel > 0 ? Math.max(0, 1 + 20 * Math.log(Studio.inputLevel) / Math.LN10 / 48) : 0
                Rectangle { width: Math.round(parent.width * parent.shown); height: parent.height; radius: 3; color: Studio.inputTooLoud ? "#ff453a" : parent.shown > 0.875 ? "#ffb224" : "#30b566" }
                HoverHandler { id: overInput }
                Tip { on: overInput.hovered; text: Studio.inputTooLoud ? "Microphone\nToo loud, it will crackle: turn it down on your sound card, or step back" : "Microphone\nThe loudest parts should reach orange, never red" }
            }
            HIconButton {
                id: monitorButton
                visible: bar.listening
                filled: true; implicitWidth: 36; iconName: "headphones"; checkable: true; checked: Studio.monitoring
                tip: "Hear yourself\nThe microphone goes through the effects of the track. With headphones only: speakers would howl" + (Studio.monitoring ? ". Delay: " + Studio.monitorDelay() : "")
                onClicked: Studio.monitoring = !Studio.monitoring
            }
            Rectangle {
                id: positionBox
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
                id: signature
                visible: bar.fitting >= 1
                text: Studio.meter
                flat: true
                tip: "Time signature\nHow many beats there are in a bar: 4/4 for most songs, 3/4 for a waltz, 6/8 for a ballad that sways"
                onClicked: meters.popup(0, height + 10)   // under the title bar, which takes the clicks to move the window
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
            HButton { id: tapButton; visible: bar.fitting >= 4; text: "Tap"; flat: true; onClicked: Studio.tapTempo(); tip: Shortcuts.withKey("Tap tempo", Shortcuts.keys.tap) + "\nClick in time with the music to find its tempo" }
            HIconButton { id: loopButton; Layout.leftMargin: 6; filled: true; implicitWidth: 36; iconName: "loop"; checkable: true; checked: Studio.looping; tip: Shortcuts.withKey("Loop", Shortcuts.keys.loop) + "\nRepeats the section over and over. Off: plays the whole song"; onClicked: Studio.setLooping(!Studio.looping) }
            HIconButton {
                id: metronomeButton
                filled: true; implicitWidth: 36; iconName: "metronome"; checkable: true; checked: Studio.metronome
                tip: Shortcuts.withKey("Metronome", Shortcuts.keys.metronome) + "\nA click on every beat, never exported. Right-click: its sound, its volume, and the bars counted before a recording"
                onClicked: Studio.setMetronome(!Studio.metronome)
                MouseArea { anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: clickMenu.popup(metronomeButton, 0, metronomeButton.height + 10) }
                component ClickChoice: HMenuItem {
                    property string what
                    property var value
                    checkable: true
                    checked: Studio.click[what] === value || (what === "volume" && Math.abs(Studio.click.volume - value) < 0.05)
                    onTriggered: Studio.setClick(what, value)
                }
                HMenu {
                    id: clickMenu
                    ClickChoice { text: "Beep"; what: "sound"; value: 0 }
                    ClickChoice { text: "Wood"; what: "sound"; value: 1 }
                    ClickChoice { text: "Tick"; what: "sound"; value: 2 }
                    HMenuSeparator {}
                    ClickChoice { text: "Soft"; what: "volume"; value: 0.25 }
                    ClickChoice { text: "Normal"; what: "volume"; value: 0.5 }
                    ClickChoice { text: "Loud"; what: "volume"; value: 1 }
                    HMenuSeparator {}
                    HMenuItem { text: "Between the beats too"; checkable: true; checked: Studio.click.halves; onTriggered: Studio.setClick("halves", !Studio.click.halves) }
                    HMenuItem { text: "Only while recording"; checkable: true; checked: Studio.click.onlyRecording; onTriggered: Studio.setClick("onlyRecording", !Studio.click.onlyRecording) }
                    HMenuSeparator {}
                    ClickChoice { text: "Record at once"; what: "countIn"; value: 0 }
                    ClickChoice { text: "Count 1 bar before recording"; what: "countIn"; value: 1 }
                    ClickChoice { text: "Count 2 bars before recording"; what: "countIn"; value: 2 }
                }
            }
            LevelMeter { id: levelMeter; visible: bar.fitting >= 5; Layout.leftMargin: 6; implicitWidth: 60; implicitHeight: 8; levelL: Studio.levelLeft; levelR: Studio.levelRight }
        }

        Item { Layout.fillWidth: true }

        HIconButton { id: searchButton; visible: bar.fitting >= 3 && !bar.home; iconName: "search"; tip: Shortcuts.withKey("Search", Shortcuts.keys.palette) + "\nFind any command, panel or track by name"; onClicked: bar.searchClicked() }
        HIconButton { id: gearButton; iconName: "gear"; tip: Shortcuts.withKey("Settings", Shortcuts.keys.settings) + "\nAudio device, appearance, folders and the options of the plugins"; onClicked: Studio.showSettings() }
        HIconButton {
            id: account
            visible: bar.fitting >= 2 && !bar.home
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
