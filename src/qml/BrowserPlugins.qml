// Browser, Plugins page: filters, then tiles in sections
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

ColumnLayout {
    id: page
    property alias search: plugins.search
    property string current: ""
    spacing: 6
    onVisibleChanged: if (visible) Qt.callLater(plugins.ensureScanned)

    PluginBrowser { id: plugins }

    Flow {
        Layout.fillWidth: true
        Layout.leftMargin: 10
        Layout.rightMargin: 10
        spacing: 4
        Repeater {
            model: plugins.kinds
            FilterChip {
                text: modelData.name
                count: modelData.key === "all" ? -1 : modelData.count
                checked: plugins.kind === modelData.key
                onClicked: plugins.kind = modelData.key
            }
        }
    }
    Flow {
        visible: plugins.kind === "effects"
        Layout.fillWidth: true
        Layout.leftMargin: 10
        Layout.rightMargin: 10
        spacing: 4
        Repeater {
            model: plugins.families
            FilterChip {
                text: modelData.name
                iconName: modelData.icon
                tint: modelData.color
                checked: plugins.family === modelData.key
                onClicked: plugins.family = checked ? "" : modelData.key
            }
        }
    }

    HFlickable {
        id: view
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: width
        contentHeight: sections.height + 10
        T.ScrollBar.vertical: HScrollBar {}
        readonly property real room: width - 20
        readonly property int columns: Math.max(1, Math.floor((room + 6) / 116))
        Column {
            id: sections
            x: 10
            width: view.room
            spacing: 12
            Repeater {
                model: plugins.sections
                Column {
                    width: sections.width
                    spacing: 4
                    Text {
                        text: modelData.title
                        topPadding: 4
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pointSize: Theme.fontSize - 1
                        font.weight: Font.DemiBold
                    }
                    // Halfstar's instruments as tiles, effects and installed plugins as a plain list
                    readonly property bool tiles: modelData.items[0].own && modelData.items[0].instrument
                    Flow {
                        width: parent.width
                        spacing: parent.tiles ? 6 : 0
                        Repeater {
                            model: modelData.items
                            Loader {
                                id: slot
                                required property var modelData
                                readonly property bool tile: modelData.own && modelData.instrument
                                width: tile ? Math.floor((sections.width - (view.columns - 1) * 6) / view.columns) : sections.width
                                sourceComponent: tile ? tileC : rowC
                                Component { id: tileC; PluginTile { plugin: slot.modelData; selected: page.current === plugin.id } }
                                Component { id: rowC; PluginRow { plugin: slot.modelData; selected: page.current === plugin.id } }
                                Connections {
                                    target: slot.item
                                    function onClicked() { page.current = slot.modelData.id; plugins.listen(slot.modelData.item) }
                                    function onActivated() { plugins.add(slot.modelData.item) }
                                    function onStarred() { plugins.toggleFavorite(slot.modelData.id) }
                                }
                            }
                        }
                    }
                }
            }
        }
        Text {
            parent: view
            anchors.centerIn: parent
            visible: plugins.sections.length === 0
            width: parent.width - 40
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: plugins.search !== "" ? "No plugin matches “" + plugins.search + "”." : "Nothing here yet."
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize
        }
    }

    // Installed plugins are looked at in the background: everything can be used meanwhile
    Text {
        visible: plugins.scanning && plugins.scanText !== ""
        Layout.fillWidth: true
        Layout.leftMargin: 10
        Layout.rightMargin: 10
        elide: Text.ElideRight
        text: "Looking at your plugins: " + plugins.scanText
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 1
    }
    Text {
        visible: !plugins.scanning && plugins.problems !== ""
        Layout.fillWidth: true
        Layout.leftMargin: 10
        Layout.rightMargin: 10
        wrapMode: Text.WordWrap
        text: "Some plugins could not be opened."
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pointSize: Theme.fontSize - 1
        HoverHandler { id: overProblems }
        Tip { on: overProblems.hovered; text: "Could not be opened\n" + plugins.problems + "\nThe folder button below scans again" }
    }
    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 10
        Layout.rightMargin: 6
        Layout.bottomMargin: 6
        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: "Drag onto a track · Double-click: instrument on a new track, effect on “" + Mixer.trackName + "”"
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize - 1
        }
        HIconButton { iconName: "community"; tip: "Community\nMore packs and plugins, made by other people"; onClicked: Studio.communityRequested() }
        HIconButton {
            iconName: "folder"
            tip: "Your plugins (VST3, VST2)\nScan again, or add a folder"
            onClicked: folderMenu.popup()
            HMenu {
                id: folderMenu
                T.Action { text: "Scan again"; onTriggered: plugins.scan() }
                T.Action { text: "Add a plugin folder…"; onTriggered: plugins.addFolder() }
            }
        }
    }
}
