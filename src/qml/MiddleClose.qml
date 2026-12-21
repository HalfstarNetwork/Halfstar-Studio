// The middle button (a click of the wheel) closes a window or a tab
import QtQuick

TapHandler {
    signal closed()
    acceptedButtons: Qt.MiddleButton
    onTapped: closed()
}
