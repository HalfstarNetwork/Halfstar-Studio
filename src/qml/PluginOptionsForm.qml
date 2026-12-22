// The options of one plugin, drawn from its descriptor (in its own window and in Settings)
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

ColumnLayout {
    id: form
    property string plugin: ""
    property var fields: []
    property bool advanced: false
    function reload() { fields = plugin !== "" ? Plugins.options(plugin) : [] }
    onPluginChanged: { advanced = false; reload() }
    spacing: 12

    Repeater {
        model: form.fields.filter(f => form.advanced || !f.advanced)
        ColumnLayout {
            id: field
            required property var modelData
            readonly property string kind: modelData.kind
            Layout.fillWidth: true
            spacing: 4
            function set(v) { Plugins.setOption(form.plugin, modelData.id, v) }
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
    HButton {
        visible: !form.advanced && form.fields.some(f => f.advanced)
        flat: true
        iconName: "down"
        text: "Advanced"
        onClicked: form.advanced = true
    }
}
