import QtQuick
import QtQuick.Controls

CheckBox {
    id: control
    implicitHeight: 30
    spacing: 8
    font.pixelSize: Theme.body
    indicator: Rectangle {
        implicitWidth: 17
        implicitHeight: 17
        x: control.leftPadding
        y: (control.height - height) / 2
        radius: 4
        color: control.checked ? Theme.accent : Theme.field
        border.color: control.visualFocus ? Theme.ink : control.checked ? Theme.accent : Theme.line
        Text {
            anchors.centerIn: parent
            text: "✓"
            visible: control.checked
            color: Theme.field
            font.bold: true
        }
    }
    contentItem: Text {
        text: control.text
        color: control.enabled ? Theme.ink : Theme.muted
        font: control.font
        leftPadding: control.indicator.width + control.spacing
        verticalAlignment: Text.AlignVCenter
    }
}
