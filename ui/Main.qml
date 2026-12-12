import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root
    required property var backend
    width: 1200
    height: 790
    minimumWidth: 680
    minimumHeight: 510
    visible: true
    title: "AutoDiag"
    color: "#10161e"
    palette.window: "#10161e"
    palette.windowText: "#e3edf8"
    palette.text: "#e3edf8"
    palette.base: "#141e29"
    palette.button: "#233247"
    palette.buttonText: "#e3edf8"
    palette.highlight: "#49d9c1"
    palette.highlightedText: "#102020"

    readonly property color ink: "#e3edf8"
    readonly property color muted: "#a5b7cc"
    readonly property color accent: "#49d9c1"
    readonly property color amber: "#f4bd77"
    readonly property color surface: "#182331"
    readonly property color line: "#2c3c50"
    readonly property var snapshot: backend.data
    readonly property var pages: ["Dashboard", "Diagnostics", "Live sensors", "Graphs",
                                   "Freeze frame", "Readiness", "Recording", "Session history",
                                   "Settings", "Debug console"]
    property int page: 0
    property string outputDirectory: backend.sessionDirectory
    property var sessionFiles: []
    property string preview: ""
    property int graphSensor: 0

    function selectPage(index) {
        page = index
        if (index === 7)
            sessionFiles = backend.sessions(outputDirectory)
    }

    component Panel: Rectangle {
        radius: 12
        color: root.surface
        border.color: root.line
    }

    component Section: Label {
        color: root.ink
        font.pixelSize: 19
        font.weight: Font.DemiBold
    }

    component Caption: Label {
        color: root.muted
        font.pixelSize: 13
        wrapMode: Text.WordWrap
    }

    component Readout: Panel {
        id: readout
        required property int sensor
        required property real ceiling
        property color highlight: root.accent
        property bool dial: false
        readonly property var reading: root.snapshot.sensors[sensor]
        implicitHeight: dial ? 242 : 132
        Layout.fillWidth: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 9
            Label {
                text: readout.reading.label
                color: root.muted
                font.pixelSize: 14
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Item {
                Layout.fillHeight: true
                Layout.fillWidth: true
                Canvas {
                    id: arc
                    anchors.fill: parent
                    visible: readout.dial
                    readonly property real ratio: readout.reading.status === "Live" ?
                                                     Math.min(1, readout.reading.number / readout.ceiling) : 0
                    onRatioChanged: requestPaint()
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        const r = Math.max(0, Math.min(width * 0.40, height * 0.64) - 8)
                        const start = Math.PI * 0.83
                        const span = Math.PI * 1.34
                        ctx.lineWidth = 10
                        ctx.lineCap = "round"
                        ctx.strokeStyle = "#324359"
                        ctx.beginPath()
                        ctx.arc(width / 2, height * 0.68, r, start, start + span)
                        ctx.stroke()
                        if (ratio > 0) {
                            ctx.strokeStyle = readout.highlight
                            ctx.beginPath()
                            ctx.arc(width / 2, height * 0.68, r, start, start + span * ratio)
                            ctx.stroke()
                        }
                    }
                }
                Label {
                    anchors.centerIn: parent
                    text: readout.reading.value
                    color: root.ink
                    font.pixelSize: readout.dial ? 32 : 23
                    font.weight: Font.DemiBold
                }
            }
            ProgressBar {
                visible: !readout.dial
                Layout.fillWidth: true
                from: 0
                to: readout.ceiling
                value: readout.reading.status === "Live" ? readout.reading.number : 0
                palette.highlight: readout.highlight
            }
            Caption {
                text: readout.reading.status
                color: readout.reading.status === "Live" ? root.accent : root.amber
            }
        }
        ToolTip.visible: hover.hovered && reading.reason.length > 0
        ToolTip.text: reading.reason
        HoverHandler { id: hover }
    }

    component Document: Panel {
        id: document
        property string heading
        property string content
        property bool monospace: false
        Layout.fillWidth: true
        implicitHeight: Math.max(117, documentBody.implicitHeight + 38)
        ColumnLayout {
            id: documentBody
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 18
            spacing: 10
            Section { visible: document.heading.length > 0; text: document.heading }
            TextEdit {
                Layout.fillWidth: true
                readOnly: true
                selectByMouse: true
                color: root.ink
                font.pixelSize: 14
                font.family: document.monospace ? "monospace" : Qt.application.font.family
                wrapMode: TextEdit.Wrap
                text: document.content.length ? document.content : "Awaiting data"
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: root.width < 800 ? 146 : 202
            color: "#141e2a"
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                spacing: 6
                Label {
                    text: "AutoDiag"
                    color: root.accent
                    font.pixelSize: 28
                    font.weight: Font.Bold
                    Layout.bottomMargin: 22
                }
                Repeater {
                    model: root.pages
                    delegate: Button {
                        required property int index
                        required property string modelData
                        Layout.fillWidth: true
                        text: modelData
                        flat: root.page !== index
                        highlighted: root.page === index
                        onClicked: root.selectPage(index)
                    }
                }
                Item { Layout.fillHeight: true }
                Caption { text: "Read-only OBD-II"; Layout.fillWidth: true }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 20
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                Section { text: root.pages[root.page]; font.pixelSize: 27; Layout.fillWidth: true }
                Label {
                    text: root.snapshot.connection
                    color: root.snapshot.active ? root.accent : root.amber
                    font.weight: Font.DemiBold
                }
                Button {
                    text: root.snapshot.active || root.snapshot.busy ? "Disconnect" : "Connect"
                    onClicked: {
                        if (root.snapshot.active || root.snapshot.busy)
                            root.backend.disconnectVehicle()
                        else
                            root.selectPage(8)
                    }
                }
            }
            Caption {
                visible: root.snapshot.error.length > 0
                text: root.snapshot.error
                color: root.amber
                Layout.fillWidth: true
            }

            ScrollView {
                id: scroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true
                onVisibleChanged: if (visible) contentItem.contentY = 0

                StackLayout {
                    width: scroll.availableWidth
                    currentIndex: root.page
                    onCurrentIndexChanged: scroll.contentItem.contentY = 0

                    ColumnLayout {
                        spacing: 12
                        RowLayout {
                            spacing: 12
                            Layout.fillWidth: true
                            Readout { sensor: 0; ceiling: 7000; dial: true }
                            Readout { sensor: 1; ceiling: 220; dial: true; highlight: "#7caaf7" }
                        }
                        GridLayout {
                            columns: root.width < 1000 ? 2 : 4
                            columnSpacing: 12
                            rowSpacing: 12
                            Layout.fillWidth: true
                            Readout { sensor: 2; ceiling: 120; highlight: root.amber }
                            Readout { sensor: 8; ceiling: 100 }
                            Readout { sensor: 3; ceiling: 100; highlight: "#7caaf7" }
                            Readout { sensor: 23; ceiling: 16 }
                        }
                    }
                    ColumnLayout {
                        Button { text: "Rescan diagnostics"; enabled: root.snapshot.active; onClicked: root.backend.rescan() }
                        Document { heading: "Confirmed"; content: root.snapshot.confirmed }
                        Document { heading: "Pending"; content: root.snapshot.pending }
                        Document { heading: "Permanent"; content: root.snapshot.permanent }
                        Document { heading: "Inspection guidance"; content: root.snapshot.guidance }
                    }
                    ColumnLayout {
                        Repeater {
                            model: root.snapshot.sensors
                            delegate: Panel {
                                id: sensorRow
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 44
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 9
                                    Label { text: sensorRow.modelData.label; color: root.ink; Layout.fillWidth: true }
                                    Label { text: sensorRow.modelData.value; color: root.accent }
                                    Caption {
                                        text: sensorRow.modelData.status
                                        Layout.preferredWidth: 104
                                        horizontalAlignment: Text.AlignRight
                                    }
                                }
                                ToolTip.visible: sensorHover.hovered && sensorRow.modelData.reason.length > 0
                                ToolTip.text: sensorRow.modelData.reason
                                HoverHandler { id: sensorHover }
                            }
                        }
                    }
                    ColumnLayout {
                        ComboBox {
                            model: root.snapshot.sensors
                            textRole: "label"
                            currentIndex: root.graphSensor
                            onActivated: root.graphSensor = currentIndex
                            Layout.fillWidth: true
                        }
                        Panel {
                            Layout.fillWidth: true
                            implicitHeight: 360
                            Canvas {
                                id: chart
                                anchors.fill: parent
                                anchors.margins: 18
                                readonly property var series: root.snapshot.graphs[root.graphSensor] || []
                                onSeriesChanged: requestPaint()
                                onWidthChanged: requestPaint()
                                onHeightChanged: requestPaint()
                                onPaint: {
                                    const ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)
                                    const valid = series.filter(v => typeof v === "number")
                                    ctx.font = "13px sans-serif"
                                    ctx.fillStyle = root.muted
                                    if (valid.length === 0) {
                                        ctx.fillText("No valid samples", 12, 26)
                                        return
                                    }
                                    const min = Math.min(...valid)
                                    const max = Math.max(...valid)
                                    const span = max === min ? 1 : max - min
                                    const plotWidth = width - 65
                                    const plotHeight = height - 40
                                    ctx.strokeStyle = root.line
                                    ctx.lineWidth = 1
                                    for (let row = 0; row <= 4; row++) {
                                        const y = 12 + row * plotHeight / 4
                                        ctx.beginPath()
                                        ctx.moveTo(60, y)
                                        ctx.lineTo(width, y)
                                        ctx.stroke()
                                        ctx.fillText((max - row * (max - min) / 4).toFixed(2), 0, y + 4)
                                    }
                                    ctx.strokeStyle = root.accent
                                    ctx.fillStyle = root.accent
                                    ctx.lineWidth = 2
                                    ctx.beginPath()
                                    let open = false
                                    for (let i = 0; i < series.length; i++) {
                                        const value = series[i]
                                        if (typeof value !== "number") { open = false; continue }
                                        const x = 60 + i * plotWidth / Math.max(1, series.length - 1)
                                        const y = max === min ? 12 + plotHeight / 2 :
                                                  12 + (max - value) * plotHeight / span
                                        if (open) ctx.lineTo(x, y)
                                        else ctx.moveTo(x, y)
                                        ctx.fillRect(x - 2, y - 2, 4, 4)
                                        open = true
                                    }
                                    ctx.stroke()
                                }
                            }
                        }
                        Caption { text: root.snapshot.sampleCount + " recent samples · gaps indicate missing readings" }
                    }
                    ColumnLayout { Document { heading: "Frame 0"; content: root.snapshot.freeze } }
                    ColumnLayout { Document { heading: "MIL and monitors since clearing"; content: root.snapshot.readiness } }
                    ColumnLayout {
                        Caption { text: "Save a CSV and a diagnostic report in the selected directory."; Layout.fillWidth: true }
                        TextField {
                            Layout.fillWidth: true
                            text: root.outputDirectory
                            onEditingFinished: root.outputDirectory = text
                            Accessible.name: "Recording directory"
                        }
                        RowLayout {
                            Button {
                                text: "Start recording"
                                enabled: root.snapshot.active && !root.snapshot.recording
                                onClicked: root.backend.startRecording(root.outputDirectory)
                            }
                            Button {
                                text: "Stop and save"
                                enabled: root.snapshot.recording
                                onClicked: root.backend.stopRecording()
                            }
                        }
                        Caption { text: root.snapshot.output; Layout.fillWidth: true }
                    }
                    ColumnLayout {
                        Button {
                            text: "Refresh sessions"
                            onClicked: root.sessionFiles = root.backend.sessions(root.outputDirectory)
                        }
                        Repeater {
                            model: root.sessionFiles
                            delegate: Button {
                                required property var modelData
                                text: modelData.name
                                Layout.fillWidth: true
                                onClicked: root.preview = root.backend.review(modelData.file)
                            }
                        }
                        Caption { visible: root.sessionFiles.length === 0; text: "No sessions in this directory" }
                        Document { visible: root.preview.length > 0; heading: "File preview"; content: root.preview; monospace: true }
                    }
                    ColumnLayout {
                        Section { text: "Serial adapter" }
                        RowLayout {
                            Layout.fillWidth: true
                            ComboBox {
                                id: serialPort
                                Layout.fillWidth: true
                                editable: true
                                model: root.backend.ports
                                Accessible.name: "Serial device path"
                            }
                            Button { text: "Refresh ports"; onClicked: root.backend.refreshPorts() }
                        }
                        GridLayout {
                            columns: 2
                            Caption { text: "Baud" }
                            ComboBox { id: baud; model: ["9600", "38400", "115200"]; currentIndex: 1 }
                            Caption { text: "Timeout (ms)" }
                            SpinBox { id: timeout; from: 1; to: 60000; value: 3000; editable: true }
                            Caption { text: "Sample delay (ms)" }
                            SpinBox { id: interval; from: 1; to: 60000; value: 1000; editable: true }
                        }
                        CheckBox { text: "Use GM-specific guidance"; onToggled: root.backend.setGm(checked) }
                        RowLayout {
                            Button {
                                text: "Connect adapter"
                                enabled: !root.snapshot.active && !root.snapshot.busy
                                onClicked: root.backend.connectVehicle(serialPort.editText, Number(baud.currentText),
                                                                        timeout.value, interval.value, false)
                            }
                            Button { text: "Start simulated demo"; onClicked: root.backend.demo() }
                        }
                    }
                    ColumnLayout {
                        Caption { text: "Escaped adapter bytes from the current session."; Layout.fillWidth: true }
                        Document { content: root.snapshot.trace; monospace: true }
                    }
                }
            }
        }
    }

    Timer {
        interval: 2500
        repeat: true
        running: true
        onTriggered: root.backend.refreshPorts()
    }
}
