// Receives what the Browser gives: sounds (files), instruments, presets and effects
import QtQuick

DropArea {
    id: area
    property bool instruments: true
    property bool effects: true
    signal itemsDropped(var items, real x, real y)
    readonly property string instrumentKey: "application/x-halfstar-instrument"
    readonly property string effectKey: "application/x-halfstar-effect"
    keys: (instruments ? ["text/uri-list", instrumentKey] : []).concat(effects ? [effectKey] : [])
    onDropped: (drop) => {
        const items = instruments ? drop.urls.map(u => u.toString()) : []
        for (const key of [instrumentKey, effectKey]) if (drop.formats.indexOf(key) >= 0) items.push(drop.getDataAsString(key))
        const x = drop.x, y = drop.y
        drop.accept(Qt.CopyAction)
        // the drag is over before tracks are added or rebuilt
        Qt.callLater(() => area.itemsDropped(items, x, y))
    }
}
