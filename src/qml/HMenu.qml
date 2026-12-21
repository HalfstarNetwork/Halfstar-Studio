// Floating menu, macOS style
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.Menu {
    id: menu
    padding: 5
    implicitWidth: Math.max(220, contentItem.implicitWidth + 10)
    font.family: Theme.fontFamily
    font.pointSize: Theme.fontSize
    delegate: HMenuItem {}
    background: MenuSurface { implicitWidth: 220 }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 80 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 60 } }
}
