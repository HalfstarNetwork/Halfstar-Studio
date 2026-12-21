// What is behind a menu or a window, out of focus. Taken once when it opens, at a tenth of its
// size: enough to blur it, and nothing to draw again while the song plays
import QtQuick
import QtQuick.Controls.Basic as T
import Halfstar.Core

ShaderEffectSource {
    id: blur
    function take() {
        const w = blur.T.ApplicationWindow.window
        if (!w || !visible || width <= 0) return
        const at = mapToItem(w.contentItem, 0, 0)
        sourceItem = w.contentItem
        sourceRect = Qt.rect(at.x, at.y, width, height)
        scheduleUpdate()
    }
    live: false
    smooth: true
    mipmap: true
    textureSize: Qt.size(Math.max(1, Math.ceil(width / 10)), Math.max(1, Math.ceil(height / 10)))
    onVisibleChanged: if (visible) Qt.callLater(take)
    onWidthChanged: Qt.callLater(take)
    onHeightChanged: Qt.callLater(take)
    Component.onCompleted: Qt.callLater(take)
}
