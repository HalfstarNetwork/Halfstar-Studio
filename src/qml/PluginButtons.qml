// What plugins add to the toolbar of an editor: a button each, or one menu with their names when there are
// more than two (none: takes no room)
import QtQuick
import QtQml
import QtQuick.Layouts
import Halfstar.Core

RowLayout {
    id: buttons
    property string place
    readonly property var actions: Plugins.actions(place)
    readonly property bool gathered: actions.length > 2
    visible: actions.length > 0
    spacing: 4
    Repeater {
        model: buttons.gathered ? [] : buttons.actions
        HIconButton { iconName: modelData.icon; tip: modelData.tip; onClicked: Plugins.run(modelData.index) }
    }
    HButton {
        id: all
        visible: buttons.gathered
        text: "Tools"
        iconName: "plugin"
        tip: "Tools\n" + buttons.actions.map(a => a.text.replace("…", "")).join("\n")
        onClicked: menu.popup(all, 0, all.height + 4)
        HMenu {
            id: menu
            Instantiator {
                model: buttons.gathered ? buttons.actions : []
                delegate: HMenuItem { text: modelData.text; iconName: modelData.icon; onTriggered: Plugins.run(modelData.index) }
                onObjectAdded: (i, item) => menu.insertItem(i, item)
                onObjectRemoved: (i, item) => menu.removeItem(item)
            }
        }
    }
}
