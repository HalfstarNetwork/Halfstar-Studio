// Modal sheet in the middle of the window: title, content and a button row
import QtQuick
import QtQuick.Controls.Basic as T
import QtQuick.Layouts
import Halfstar.Core

T.Popup {
    id: dlg
    property string title
    default property alias content: body.data
    property alias buttons: buttonRow.data
    anchors.centerIn: parent
    modal: true
    focus: true
    padding: 0
    closePolicy: T.Popup.CloseOnEscape
    width: 540

    background: MenuSurface {}

    contentItem: ColumnLayout {
        MiddleClose { onClosed: if (dlg.closePolicy !== T.Popup.NoAutoClose) dlg.close() }
        spacing: 0
        Text {
            visible: dlg.title !== ""
            Layout.fillWidth: true
            Layout.margins: 20
            Layout.bottomMargin: 6
            text: dlg.title
            color: Theme.text
            font.family: Theme.fontFamily
            font.pointSize: Theme.fontSize + 3
            font.weight: Font.DemiBold
        }
        ColumnLayout {
            id: body
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 20
            Layout.topMargin: 10
            spacing: 12
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
        RowLayout {
            id: buttonRow
            Layout.fillWidth: true
            Layout.margins: 14
            spacing: 8
        }
    }
}
