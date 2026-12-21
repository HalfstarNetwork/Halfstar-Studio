// Options of one plugin, drawn from its descriptor
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

HDialog {
    id: dlg
    property string plugin: ""
    property var fields: []
    function show(name) { plugin = name; fields = Plugins.options(name); title = Plugins.titleOf(name); open() }
    width: 520

    Repeater {
        model: dlg.fields
        ColumnLayout {
            id: field
            required property var modelData
            readonly property string kind: modelData.kind
            Layout.fillWidth: true
            spacing: 4
            function set(v) { Plugins.setOption(dlg.plugin, modelData.id, v) }
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                HCheckBox { visible: field.kind === "check"; text: field.modelData.label; checked: field.modelData.value === true; onToggled: field.set(checked) }
                FormLabel { visible: field.kind !== "check"; text: field.modelData.label; Layout.preferredWidth: 170 }
                HComboBox {
                    visible: field.kind === "choice"
                    Layout.fillWidth: true
                    model: field.modelData.choices
                    currentIndex: Math.max(0, field.modelData.choices.indexOf(field.modelData.value))
                    onActivated: (i) => field.set(field.modelData.choices[i])
                }
                HTextField {
                    visible: field.kind === "text" || field.kind === "secret"
                    Layout.fillWidth: true
                    text: field.kind === "text" || field.kind === "secret" ? field.modelData.value : ""
                    echoMode: field.kind === "secret" ? TextInput.Password : TextInput.Normal
                    onEditingFinished: field.set(text)
                }
                HSlider {
                    id: number
                    visible: field.kind === "number"
                    Layout.fillWidth: true
                    from: field.modelData.min; to: field.modelData.max; stepSize: field.modelData.step
                    value: field.kind === "number" ? field.modelData.value : 0
                    onPressedChanged: if (!pressed) field.set(value)
                }
                Text { visible: field.kind === "number"; text: Math.round(number.value * 100) / 100 + field.modelData.suffix; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; Layout.preferredWidth: 60 }
            }
            Text { visible: text !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: field.modelData.hint; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize - 1 }
        }
    }
    buttons: [ Item { Layout.fillWidth: true }, HButton { primary: true; text: "Done"; onClicked: { dlg.forceActiveFocus(); dlg.close() } } ]
}
