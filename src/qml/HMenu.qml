// Floating menu, macOS style
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

T.Menu {
    id: menu
    padding: 5
    // As wide as its longest line: a label never runs into its shortcut
    property real widest: 210
    implicitWidth: widest + 10
    function measure() {
        let w = 210
        for (let i = 0; i < count; ++i) { const item = itemAt(i); if (item) w = Math.max(w, item.implicitWidth) }
        widest = w
    }
    onAboutToShow: { measure(); Hints.putAway() }
    onCountChanged: if (visible) measure()
    font.family: Theme.fontFamily
    font.pointSize: Theme.fontSize
    delegate: HMenuItem {}
    background: MenuSurface { implicitWidth: 220 }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 80 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 60 } }
}
