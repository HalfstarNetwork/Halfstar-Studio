// Placeholder of the sound browser (ported in the next step)
import QtQuick
import Halfstar.Core

Rectangle {
    signal closeRequested()
    color: Theme.panel
    Text { anchors.centerIn: parent; text: "Browser"; font.family: Theme.fontFamily; font.pointSize: Theme.fontSize; color: Theme.textDim }
}
