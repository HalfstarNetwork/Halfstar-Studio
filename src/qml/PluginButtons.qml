// Buttons that plugins add to the toolbar of an editor (none: takes no room)
import QtQuick
import QtQuick.Layouts
import Halfstar.Core

RowLayout {
    property string place
    visible: buttons.count > 0
    spacing: 4
    Repeater {
        id: buttons
        model: Plugins.actions(place)
        HIconButton { iconName: modelData.icon; tip: modelData.tip; onClicked: Plugins.run(modelData.index) }
    }
}
