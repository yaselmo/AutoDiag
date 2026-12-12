import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Panel {
    id: gauge
    required property var reading
    required property int maximum
    required property int majorStep
    required property int minorStep
    property int scaleDivisor: 1
    property color tone: Theme.accent
    property real position: reading.status === "Live" ? Math.max(0, Math.min(1, reading.number / maximum)) : 0
    Behavior on position { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
    implicitHeight: 244
    Accessible.role: Accessible.Indicator
    Accessible.name: reading.label + " " + reading.value + " " + reading.unit + " " + reading.status

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.inset
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            Label {
                text: gauge.reading.label
                color: Theme.ink
                font.pixelSize: Theme.body
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }
            Badge { text: gauge.reading.status; tone: Theme.statusColor(text) }
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Canvas {
                id: dial
                anchors.fill: parent
                readonly property real position: gauge.position
                readonly property bool live: gauge.reading.status === "Live"
                onPositionChanged: requestPaint()
                onLiveChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    const r = Math.min(width / 2 - 8, height * 0.51)
                    if (r < 25) return
                    const x = width / 2
                    const y = height * 0.62
                    const start = Math.PI * 0.75
                    const sweep = Math.PI * 1.5
                    function arc(radius, end, color, stroke) {
                        ctx.strokeStyle = color
                        ctx.lineWidth = stroke
                        ctx.beginPath()
                        ctx.arc(x, y, radius, start, end)
                        ctx.stroke()
                    }
                    arc(r, start + sweep, Theme.line, 4)
                    if (live && position > 0)
                        arc(r, start + sweep * position, gauge.tone, 4)
                    ctx.font = "12px sans-serif"
                    ctx.textAlign = "center"
                    ctx.textBaseline = "middle"
                    ctx.fillStyle = Theme.muted
                    for (let i = 0; i <= gauge.maximum; i += gauge.minorStep) {
                        const angle = start + sweep * i / gauge.maximum
                        const major = i % gauge.majorStep === 0
                        const c = Math.cos(angle)
                        const s = Math.sin(angle)
                        ctx.strokeStyle = major ? Theme.muted : Theme.line
                        ctx.lineWidth = major ? 1.4 : 1
                        ctx.beginPath()
                        ctx.moveTo(x + c * (r - 6), y + s * (r - 6))
                        ctx.lineTo(x + c * (r - (major ? 14 : 10)), y + s * (r - (major ? 14 : 10)))
                        ctx.stroke()
                        if (major)
                            ctx.fillText(String(i / gauge.scaleDivisor), x + c * (r - 25), y + s * (r - 25))
                    }
                    if (live) {
                        const angle = start + sweep * position
                        ctx.fillStyle = gauge.tone
                        ctx.beginPath()
                        ctx.arc(x + Math.cos(angle) * r, y + Math.sin(angle) * r, 4, 0, Math.PI * 2)
                        ctx.fill()
                    }
                }
            }
            Column {
                anchors.horizontalCenter: parent.horizontalCenter
                y: parent.height * 0.49
                Label {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: gauge.reading.value
                    color: Theme.ink
                    font.pixelSize: 34
                    font.weight: Font.DemiBold
                }
                Label {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: gauge.reading.unit
                    color: Theme.muted
                    font.pixelSize: Theme.small
                }
            }
        }
        Label {
            Layout.alignment: Qt.AlignHCenter
            text: gauge.scaleDivisor > 1 ? "Scale × " + gauge.scaleDivisor.toLocaleString(Qt.locale(), "f", 0) + " " + gauge.reading.unit
                                         : "Scale in " + gauge.reading.unit
            color: Theme.muted
            font.pixelSize: Theme.small
        }
    }
}
