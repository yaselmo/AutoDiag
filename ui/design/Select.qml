import QtQuick
import QtQuick.Controls

ComboBox {
    id: control
    implicitHeight: 36
    font.pixelSize: Theme.body
    leftPadding: 10
    rightPadding: 34
    indicator: Icon {
        name: "chevron"
        width: 15
        height: 15
        x: control.width - width - 10
        y: (control.height - height) / 2
    }
    background: Rectangle {
        radius: Theme.radius
        color: control.hovered ? Theme.hover : Theme.field
        border.color: control.activeFocus ? Theme.accent : Theme.line
    }
    contentItem: TextInput {
        text: control.editable ? control.editText : control.displayText
        color: Theme.ink
        selectionColor: Theme.selected
        selectedTextColor: Theme.ink
        font: control.font
        verticalAlignment: TextInput.AlignVCenter
        readOnly: !control.editable
        activeFocusOnPress: control.editable
        selectByMouse: control.editable
        validator: control.validator
        clip: true
    }
    delegate: ItemDelegate {
        required property var modelData
        required property int index
        width: control.width
        height: 34
        highlighted: control.highlightedIndex === index
        text: control.textRole ? modelData[control.textRole] : modelData
        contentItem: Text {
            text: parent.text
            font: control.font
            color: parent.highlighted ? Theme.accent : Theme.ink
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle { color: parent.highlighted ? Theme.selected : Theme.panel }
    }
    popup: Popup {
        y: control.height + 3
        width: control.width
        implicitHeight: Math.min(260, contentItem.implicitHeight + 2)
        padding: 1
        contentItem: ListView {
            implicitHeight: contentHeight
            clip: true
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            ScrollBar.vertical: ScrollBar {}
        }
        background: Rectangle { radius: Theme.radius; color: Theme.panel; border.color: Theme.line }
    }
}
