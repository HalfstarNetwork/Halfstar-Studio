import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.MenuItem {
    id: item
    property string iconName: ""
    property string shortcutText: action && action.shortcut ? String(action.shortcut) : ""
    implicitWidth: Math.max(200, label.implicitWidth + keys.implicitWidth + 64)
    implicitHeight: 26
    font.family: Theme.fontFamily
    font.pointSize: Theme.fontSize
    leftPadding: 26
    rightPadding: 12

    contentItem: Item {
        Text {
            id: label
            anchors.verticalCenter: parent.verticalCenter
            text: item.text.replace("&", "")
            font: item.font
            color: !item.enabled ? Theme.textDim : item.highlighted ? "#ffffff" : Theme.text
        }
        Text {
            id: keys
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: item.shortcutText
            font: item.font
            color: item.highlighted ? Qt.rgba(1, 1, 1, 0.8) : Theme.textDim
        }
    }
    indicator: Text {
        x: 9
        anchors.verticalCenter: parent.verticalCenter
        visible: item.checked
        text: "✓"
        font: item.font
        color: item.highlighted ? "#ffffff" : Theme.text
    }
    Icon {
        x: 7
        anchors.verticalCenter: parent.verticalCenter
        visible: item.iconName !== "" && !item.checked
        name: item.iconName
        size: 13
        color: !item.enabled ? Theme.textDim : item.highlighted ? "#ffffff" : Theme.text
    }
    arrow: Text {
        x: item.width - width - 10
        anchors.verticalCenter: parent.verticalCenter
        visible: item.subMenu
        text: "›"
        font.pointSize: Theme.fontSize + 2
        color: item.highlighted ? "#ffffff" : Theme.textDim
    }
    background: Rectangle {
        radius: Looks.glass ? 8 : 5
        color: item.highlighted && item.enabled ? Theme.accent : "transparent"
    }
}
