// One page of the Settings window: title, subtitle and a form
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

Flickable {
    id: page
    property string title
    property string subtitle
    default property alias content: form.data
    contentHeight: col.implicitHeight + 40
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    T.ScrollBar.vertical: T.ScrollBar {}
    ColumnLayout {
        id: col
        x: 26; y: 22
        width: page.width - 52
        spacing: 6
        Text { text: page.title; color: Theme.text; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize + 5; font.weight: Font.DemiBold }
        Text { Layout.fillWidth: true; text: page.subtitle; wrapMode: Text.WordWrap; color: Theme.textDim; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize }
        Item { implicitHeight: 12 }
        GridLayout {
            id: form
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 14
            rowSpacing: 12
        }
    }
}
