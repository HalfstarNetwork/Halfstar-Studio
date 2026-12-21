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
    property list<Item> interactive
    // Panels known to the window (for the Window menu)
    property var workspace
    signal homeClicked()
    signal searchClicked()

    height: 46
    color: Theme.window
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        spacing: 2

        HIconButton {
            id: logo
            implicitWidth: 34
            tip: "Projects (Ctrl+Shift+O)"
            contentItem: Item {
                Image { anchors.centerIn: parent; source: "qrc:/icons/halfstar.png"; width: 20; height: 20; sourceSize: Qt.size(40, 40) }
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
            implicitWidth: projectRow.implicitWidth + 20
            hoverEnabled: true
            contentItem: Row {
                id: projectRow
                spacing: 6
                leftPadding: 10
                Text {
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
            HIconButton { filled: true; implicitWidth: 36; iconName: "stop"; tip: "Stop — press twice to go back to the start"; onClicked: Studio.stop() }
            HIconButton { filled: true; implicitWidth: 36; iconName: Studio.playing ? "stop" : "play"; checkable: true; checked: Studio.playing; tip: "Play / Pause (Space)"; onClicked: Studio.togglePlay() }
            HIconButton {
                filled: true; implicitWidth: 36; checkable: true; checked: Studio.recordArmed
                tip: "Arm recording on the selected audio track"
                contentItem: Item { Rectangle { anchors.centerIn: parent; width: 10; height: 10; radius: 5; color: Studio.recordArmed ? "#ff453a" : Theme.text } }
                onClicked: Studio.setRecordArmed(!Studio.recordArmed)
            }
            HIconButton { filled: true; implicitWidth: 36; iconName: "capture"; tip: "Capture: turns what you just played on the selected instrument into a clip (Ctrl+Shift+C)"; onClicked: Studio.capture() }
            Rectangle {
                Layout.leftMargin: 6
                implicitWidth: 108
                implicitHeight: 30
                radius: 7
                color: Theme.field
                border.width: 1
                border.color: Theme.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.12)
                Text {
                    anchors.centerIn: parent
                    text: Studio.countingIn ? "count-in" : Studio.position
                    font.family: Theme.monoFamily
                    font.pointSize: Theme.fontSize + 0.5
                    color: Theme.text
                }
            }
            BpmField { Layout.leftMargin: 2 }
            HButton { text: "Tap"; flat: true; onClicked: Studio.tapTempo(); T.ToolTip.visible: hovered; T.ToolTip.delay: 600; T.ToolTip.text: "Click in time to set the tempo" }
            HIconButton { Layout.leftMargin: 6; filled: true; implicitWidth: 36; iconName: "loop"; checkable: true; checked: Studio.looping; tip: "Loop the section"; onClicked: Studio.setLooping(!Studio.looping) }
            HIconButton { filled: true; implicitWidth: 36; iconName: "metronome"; checkable: true; checked: Studio.metronome; tip: "Metronome"; onClicked: Studio.setMetronome(!Studio.metronome) }
            LevelMeter { Layout.leftMargin: 6; implicitWidth: 60; implicitHeight: 8; levelL: Studio.levelLeft; levelR: Studio.levelRight }
        }

        Item { Layout.fillWidth: true }

        HIconButton { iconName: "search"; tip: "Search commands (Ctrl+K)"; onClicked: bar.searchClicked() }
        HIconButton { iconName: "gear"; tip: "Settings (Ctrl+,)"; onClicked: Studio.showSettings() }
        Item { width: 6 }

        // Window buttons
        CaptionButton { id: minBtn; iconName: "win-minimize"; onClicked: Studio.minimizeWindow(bar.window) }
        CaptionButton {
            id: maxBtn
            iconName: bar.window && bar.window.visibility === 4 /* Maximized */ ? "win-restore" : "win-maximize"
            onClicked: Studio.toggleMaximized(bar.window)
        }
        CaptionButton { id: closeBtn; iconName: "win-close"; danger: true; onClicked: bar.window.close() }
    }
}
