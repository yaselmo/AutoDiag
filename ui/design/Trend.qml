import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Panel {
    id: chart
    required property var times
    required property var series
    required property string unit
    property real range: 30
    property bool showStats: true
    property alias heading: title.text
    readonly property real endTime: times.length ? times[times.length - 1] : 0
    readonly property var plotted: series.map((line, index) => {
        const points = []
        const start = endTime - range
        let min = Infinity, max = -Infinity, sum = 0, count = 0
        for (let i = 0; i < times.length; ++i) {
            if (times[i] < start) continue
            const reading = line.values[i]
            const value = typeof reading === "number" && isFinite(reading) ? reading : null
            points.push([times[i] - endTime, value])
            if (value === null) continue
            min = Math.min(min, value)
            max = Math.max(max, value)
            sum += value
            ++count
        }
        return {label: line.label, points, min, max, count, average: sum / count,
            color: Theme.seriesColors[index % Theme.seriesColors.length]}
    })

    function format(value) {
        const places = unit === "rpm" || unit === "s" ? 0 : unit === "V" ? 3 : 1
        return String(Number(value.toFixed(places)))
    }

    implicitHeight: content.implicitHeight + 2 * Theme.inset
    ColumnLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.inset
        spacing: 9

        Label {
            id: title
            color: Theme.ink
            font.pixelSize: Theme.heading
            font.weight: Font.DemiBold
        }
        Canvas {
            id: plot
            Layout.fillWidth: true
            Layout.preferredHeight: chart.showStats ? 290 : 145
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            Connections {
                target: chart
                function onPlottedChanged() { plot.requestPaint() }
                function onRangeChanged() { plot.requestPaint() }
                function onUnitChanged() { plot.requestPaint() }
            }
            Accessible.role: Accessible.Graphic
            Accessible.name: title.text + ", past " + chart.range + " seconds, " + chart.unit

            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                const left = 61, right = width - 15, top = 24, bottom = height - 27
                if (right <= left) return
                const valid = chart.plotted.filter(line => line.count > 0)
                let low = valid.length ? Math.min(...valid.map(line => line.min)) : 0
                let high = valid.length ? Math.max(...valid.map(line => line.max)) : 1
                if (high === low) {
                    const padding = Math.max(Math.abs(low) * 0.05, chart.unit === "V" ? 0.1 : 1)
                    low -= padding
                    high += padding
                }
                const rawStep = (high - low) / 4
                const power = Math.pow(10, Math.floor(Math.log10(rawStep)))
                const step = ([1, 2, 2.5, 5, 10].find(n => n * power >= rawStep) || 10) * power
                low = Math.floor(low / step) * step
                high = Math.ceil(high / step) * step
                const rows = Math.max(1, Math.round((high - low) / step))
                const decimals = Math.min(6, Math.max(0, -Math.floor(Math.log10(step)) + (step / power === 2.5 ? 1 : 0)))
                ctx.font = "11px sans-serif"
                ctx.textBaseline = "middle"
                ctx.fillStyle = Theme.muted
                ctx.strokeStyle = Theme.line
                ctx.lineWidth = 1
                ctx.textAlign = "left"
                ctx.fillText(chart.unit, 2, 9)
                for (let i = 0; i <= rows; ++i) {
                    const y = bottom - i * (bottom - top) / rows
                    ctx.textAlign = "right"
                    if (valid.length) ctx.fillText((low + i * step).toFixed(decimals), left - 9, y)
                    ctx.beginPath()
                    ctx.moveTo(left, y)
                    ctx.lineTo(right, y)
                    ctx.stroke()
                }
                for (let i = 0; i <= 4; ++i) {
                    const x = left + i * (right - left) / 4
                    ctx.textAlign = i === 4 ? "right" : i === 0 ? "left" : "center"
                    const seconds = Number((chart.range * (i / 4 - 1)).toFixed(2))
                    ctx.fillText(seconds + " s", x, bottom + 13)
                    ctx.beginPath()
                    ctx.moveTo(x, top)
                    ctx.lineTo(x, bottom)
                    ctx.stroke()
                }
                if (!valid.length) {
                    ctx.textAlign = "center"
                    ctx.fillText("No readings in this range", (left + right) / 2, (top + bottom) / 2)
                }
                for (const line of valid) {
                    ctx.strokeStyle = line.color
                    ctx.fillStyle = line.color
                    ctx.lineWidth = 1.8
                    ctx.beginPath()
                    let open = false
                    for (const [age, value] of line.points) {
                        if (value === null) {
                            open = false
                            continue
                        }
                        const x = right + age * (right - left) / chart.range
                        const y = bottom - (value - low) * (bottom - top) / (high - low)
                        if (open) ctx.lineTo(x, y)
                        else {
                            ctx.moveTo(x, y)
                            ctx.fillRect(x - 1, y - 1, 2, 2)
                        }
                        open = true
                    }
                    ctx.stroke()
                }
            }
        }
        Repeater {
            model: chart.showStats ? chart.plotted.length : 0
            delegate: RowLayout {
                required property int index
                readonly property var line: chart.plotted[index]
                Layout.fillWidth: true
                spacing: 10

                Rectangle { width: 8; height: 8; radius: 2; color: parent.line.color }
                Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 48
                    text: parent.line.label
                    color: Theme.ink
                    font.pixelSize: Theme.small
                    elide: Text.ElideRight
                    ToolTip.visible: truncated && hover.hovered
                    ToolTip.text: text
                    HoverHandler { id: hover }
                }
                Repeater {
                    model: ["Min", "Max", "Avg"]
                    delegate: Column {
                        id: metric
                        required property int index
                        required property string modelData
                        readonly property var line: parent.line
                        Layout.preferredWidth: 64
                        Label { text: metric.modelData; color: Theme.muted; font.pixelSize: Theme.small }
                        Label {
                            text: metric.line.count ? chart.format([metric.line.min, metric.line.max,
                                   metric.line.average][metric.index]) : "—"
                            color: Theme.ink
                            font.pixelSize: Theme.small
                        }
                    }
                }
            }
        }
    }
}
