import QtQuick

Rectangle {
    id: badge
    property alias text: label.text
    property color tone: Theme.muted
    implicitWidth: label.implicitWidth + 24
    implicitHeight: 25
    radius: 5
    color: Qt.tint(Theme.panel, Qt.rgba(tone.r, tone.g, tone.b, 0.10))
    Text {
        id: label
        anchors.centerIn: parent
        color: badge.tone
        font.pixelSize: Theme.small
        font.weight: Font.DemiBold
    }
}
