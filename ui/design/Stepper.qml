import QtQuick
import QtQuick.Controls

SpinBox {
    id: control
    editable: true
    implicitHeight: 36
    implicitWidth: 144
    font.pixelSize: Theme.body
    contentItem: TextInput {
        text: control.textFromValue(control.value, control.locale)
        color: Theme.ink
        selectionColor: Theme.selected
        selectedTextColor: Theme.ink
        font: control.font
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        readOnly: !control.editable
        validator: control.validator
        inputMethodHints: Qt.ImhDigitsOnly
        selectByMouse: true
    }
    background: Rectangle {
        radius: Theme.radius
        color: Theme.field
        border.color: control.activeFocus ? Theme.accent : Theme.line
    }
    down.indicator: Rectangle {
        x: 1; y: 1; width: 30; height: control.height - 2
        radius: Theme.radius
        color: control.down.pressed ? Theme.line : Theme.hover
        Text { anchors.centerIn: parent; text: "−"; color: Theme.ink }
    }
    up.indicator: Rectangle {
        x: control.width - width - 1; y: 1; width: 30; height: control.height - 2
        radius: Theme.radius
        color: control.up.pressed ? Theme.line : Theme.hover
        Text { anchors.centerIn: parent; text: "+"; color: Theme.ink }
    }
}
