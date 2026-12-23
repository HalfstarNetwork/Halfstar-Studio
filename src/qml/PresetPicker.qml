// Preset of an instrument or effect: pick, save, favourite, delete
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

RowLayout {
    id: picker
    property string kind
    property string prefix
    property var list: kind ? Params.presets(kind) : []
    property string current: ""
    spacing: 6
    readonly property bool tight: width < 300      // the name of the preset first
    Connections { target: Params; function onPresetsChanged() { picker.list = Params.presets(picker.kind) } }
    onKindChanged: { list = kind ? Params.presets(kind) : []; Qt.callLater(recognize) }
    onPrefixChanged: Qt.callLater(recognize)
    // Shows the name of the preset the settings come from (dropped from the Browser, template...)
    function recognize() { current = kind && prefix ? Params.currentPreset(prefix, kind) : "" }
    Component.onCompleted: recognize()

    Text { visible: !picker.tight; text: "Preset"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; color: Theme.textDim }
    HComboBox {
        id: combo
        tip: "Preset\nReady-made settings, to start from"
        Layout.fillWidth: true
        model: [{ name: "— choose —" }].concat(picker.list.map(p => ({ name: (p.favorite ? "★ " : "") + p.name + (!p.factory ? "  (yours)" : p.library && p.library !== "Factory Presets" ? "  ·  " + p.library : "") })))
        textRole: "name"
        currentIndex: Math.max(0, picker.list.findIndex(p => p.name === picker.current) + 1)
        onActivated: (i) => {
            if (i <= 0) return
            picker.current = picker.list[i - 1].name
            Params.applyPreset(picker.prefix, picker.kind, picker.current)
        }
    }
    HIconButton {
        iconName: "star"
        checkable: true
        enabled: picker.current !== ""
        checked: picker.list.some(p => p.name === picker.current && p.favorite)
        tip: "Favourite\nFind it in ★ Favourites, in the Browser"
        onClicked: Params.setFavorite(picker.kind, picker.current, checked)
    }
    HIconButton { iconName: "save"; tip: "Save as a preset\nKeeps these settings for your other projects"; onClicked: Params.savePreset(picker.prefix, picker.kind) }
    HIconButton {
        iconName: "trash"
        visible: enabled || !picker.tight
        tip: "Delete this preset (your presets only)"
        enabled: picker.list.some(p => p.name === picker.current && !p.factory)
        onClicked: { Params.removePreset(picker.kind, picker.current); picker.current = "" }
    }
}
