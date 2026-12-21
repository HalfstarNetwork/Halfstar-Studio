// Options of one plugin, in a window of their own
import QtQuick
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    function show(name) { form.plugin = name; form.reload(); title = Plugins.titleOf(name); open() }
    width: 520
    PluginOptionsForm { id: form; Layout.fillWidth: true }
    buttons: [ Item { Layout.fillWidth: true }, HButton { primary: true; text: "Done"; onClicked: { dlg.forceActiveFocus(); dlg.close() } } ]
}
