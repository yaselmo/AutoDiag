import QtQuick
import QtQuick.Controls

TextField {
    id: control
    color: Theme.ink
    placeholderTextColor: Theme.muted
    selectionColor: Theme.selected
    selectedTextColor: Theme.ink
    font.pixelSize: Theme.body
    implicitHeight: 36
    verticalAlignment: TextInput.AlignVCenter
    leftPadding: 10
    rightPadding: 10
    background: Rectangle {
        radius: Theme.radius
        color: Theme.field
        border.color: control.activeFocus ? Theme.accent : Theme.line
    }
}
