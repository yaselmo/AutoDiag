import QtQuick
import QtQuick.Controls

Button {
    id: control
    property bool primary: false
    property bool selected: false
    property string symbol: ""
    property bool compact: false
    property bool navigation: false

    implicitHeight: navigation ? 38 : 36
    implicitWidth: compact ? 38 : Math.max(42, Math.ceil(measure.advanceWidth) + (symbol ? 28 : 0) + (navigation ? 2 : 0) + 24)
    padding: 10
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    font.pixelSize: Theme.body
    font.weight: primary || selected ? Font.DemiBold : Font.Normal
    Accessible.name: text
    ToolTip.visible: compact && hovered
    ToolTip.text: text

    TextMetrics { id: measure; text: control.text; font: control.font }

    background: Rectangle {
        radius: Theme.radius
        color: !control.enabled ? (control.navigation ? "transparent" : Theme.panel)
            : control.down ? Theme.line
            : control.primary ? (control.hovered ? "#a0dbd0" : Theme.accent)
            : control.selected ? Theme.selected
            : control.hovered ? Theme.hover
            : control.navigation ? "transparent" : Theme.field
        border.width: control.visualFocus || !control.navigation ? 1 : 0
        border.color: control.visualFocus ? Theme.accent :
            control.primary && control.enabled ? "transparent" : Theme.line

        Rectangle {
            visible: control.navigation && control.selected
            width: 3
            height: 19
            radius: 1
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.accent
        }
    }

    contentItem: Row {
        spacing: 9
        leftPadding: control.compact ? Math.max(0, (control.availableWidth - 17) / 2) : control.navigation ? 2 : 0
        readonly property color foreground: !control.enabled ? "#86919e"
            : control.primary ? Theme.field : control.selected ? Theme.accent : Theme.ink
        Icon {
            visible: control.symbol !== ""
            name: control.symbol
            width: 17
            height: 17
            anchors.verticalCenter: parent.verticalCenter
            color: control.navigation && !control.selected ? Theme.muted : parent.foreground
        }
        Text {
            visible: !control.compact
            text: control.text
            font: control.font
            color: parent.foreground
            anchors.verticalCenter: parent.verticalCenter
            elide: control.navigation ? Text.ElideRight : Text.ElideNone
            width: control.navigation ? Math.max(0, control.availableWidth - 28) : implicitWidth
        }
    }
}
