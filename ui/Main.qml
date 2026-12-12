import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import "design"

ApplicationWindow {
    id: root
    required property var backend
    width: 1280
    height: 900
    minimumWidth: 680
    minimumHeight: 510
    visible: true
    title: "AutoDiag"
    color: Theme.background
    font.pixelSize: Theme.body
    palette.window: Theme.background
    palette.windowText: Theme.ink
    palette.text: Theme.ink
    palette.base: Theme.field
    palette.button: Theme.panel
    palette.buttonText: Theme.ink
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.field

    readonly property var snapshot: backend.data
    readonly property var pages: ["Dashboard", "Diagnostics", "Live sensors", "Graphs",
        "Freeze frame", "Readiness", "Recording", "Session history", "Settings", "Debug console"]
    readonly property var icons: ["dashboard", "fault", "sensors", "graphs", "frame", "ready",
        "record", "history", "settings", "console"]
    readonly property bool compactNav: width < 870
    readonly property bool smallWorkspace: width < 900
    property int page: 0
    property string outputDirectory: backend.sessionDirectory
    property var sessionGroups: []
    property string preview: ""
    property string previewName: ""
    property var graphSensors: [0]
    property int sensorCandidate: 0
    property string expandedFault: ""
    property var sensorLabels: []
    Component.onCompleted: sensorLabels = snapshot.sensors.map(sensor => sensor.label)
    property var pausedData: null
    property int timeRange: 30
    property string sensorQuery: ""
    property string traceQuery: ""
    property int traceDirection: 0
    property string serialPath: backend.ports.length ? backend.ports[0] : ""
    property int baudIndex: 1
    property int timeoutMs: 3000
    property int intervalMs: 1000
    property bool gm: false
    readonly property string graphUnit: graphSensors.length ? snapshot.sensors[graphSensors[0]].unit : ""
    readonly property var graphRanges: [5, 10, 15, 30, 60, 120]
    readonly property var graphSnapshot: pausedData || snapshot

    function refreshSessions() { sessionGroups = backend.sessionGroups(outputDirectory) }
    onActiveFocusItemChanged: {
        const focused = activeFocusItem
        if (!focused || !pageLoader.item) return
        let item = focused
        while (item && item !== pageLoader.item) item = item.parent
        if (!item) return
        const top = focused.mapToItem(flick.contentItem, 0, 0).y
        if (top < flick.contentY) flick.contentY = Math.max(0, top - 10)
        else if (top + focused.height > flick.contentY + flick.height)
            flick.contentY = Math.min(flick.contentHeight - flick.height, top + focused.height - flick.height + 10)
    }
    onPageChanged: {
        if (page === 7) refreshSessions()
        viewport.contentY = 0
    }
    onOutputDirectoryChanged: {
        if (page === 7) refreshSessions()
    }
    onSnapshotChanged: {
        if (pausedData && (pausedData.demo !== snapshot.demo || snapshot.sampleCount === 0))
            pausedData = null
    }

    function toggleSensor(index) {
        if (graphSensors.includes(index)) {
            graphSensors = graphSensors.filter(sensor => sensor !== index)
        } else if (!graphUnit || snapshot.sensors[index].unit === graphUnit) {
            graphSensors = graphSensors.concat([index])
        } else {
            graphSensors = [index]
        }
        sensorCandidate = index
    }
    function series(data, ids) {
        return ids.map(index => ({label: data.sensors[index].label, values: data.graphs[index]}))
    }
    function elapsed(value) {
        const part = n => String(n).padStart(2, "0")
        return part(Math.floor(value / 3600)) + ":" + part(Math.floor(value / 60) % 60) + ":" + part(value % 60)
    }
    function dateText(stamp) {
        const date = new Date(stamp)
        return isNaN(date.getTime()) ? stamp : Qt.formatDateTime(date, "dd MMM yyyy · HH:mm:ss")
    }

    component Body: Label {
        color: Theme.ink
        font.pixelSize: Theme.body
        textFormat: Text.PlainText
    }
    component Muted: Body {
        color: Theme.muted
        font.pixelSize: Theme.small
        wrapMode: Text.Wrap
    }
    component Heading: Body {
        font.pixelSize: Theme.heading
        font.weight: Font.DemiBold
    }
    component Divider: Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        color: Theme.line
    }
    component Dot: Rectangle {
        implicitWidth: 7
        implicitHeight: 7
        radius: 4
        color: Theme.accent
    }
    component Block: Panel {
        id: block
        default property alias contents: content.data
        property alias spacing: content.spacing
        implicitHeight: content.implicitHeight + Theme.inset * 2
        ColumnLayout {
            id: content
            width: parent.width - Theme.inset * 2
            x: Theme.inset
            y: Theme.inset
            spacing: Theme.gap
        }
    }
    component Metric: ColumnLayout {
        property alias label: metricLabel.text
        property alias value: metricValue.text
        property alias tone: metricValue.color
        spacing: 3
        Layout.fillWidth: true
        Muted { id: metricLabel; Layout.fillWidth: true }
        Heading { id: metricValue; font.pixelSize: 22 }
    }
    component Telemetry: Block {
        id: card
        required property int sensor
        Layout.preferredWidth: 1
        Layout.fillHeight: true
        required property string symbol
        property string label: reading.label
        readonly property var reading: root.snapshot.sensors[sensor]
        RowLayout {
            Layout.fillWidth: true
            Icon { name: card.symbol; color: Theme.blue }
            Muted { text: card.label; Layout.fillWidth: true }
        }
        RowLayout {
            Heading { text: card.reading.value; font.pixelSize: 23 }
            Muted { text: card.reading.unit; Layout.alignment: Qt.AlignBaseline }
        }
        Muted {
            visible: card.reading.status !== "Live"
            text: card.reading.status
            color: Theme.statusColor(text)
        }
        ToolTip.visible: cardHover.hovered && card.reading.reason.length > 0
        ToolTip.text: card.reading.reason
        HoverHandler { id: cardHover }
    }
    component Detail: ColumnLayout {
        property alias label: detailLabel.text
        property alias value: detailValue.text
        spacing: 4
        Layout.fillWidth: true
        Muted { id: detailLabel; font.weight: Font.DemiBold; Layout.fillWidth: true }
        Body { id: detailValue; Layout.fillWidth: true; wrapMode: Text.Wrap }
    }
    component TableRow: Rectangle {
        id: tableRow
        required property string label
        required property string availability
        property string reading: ""
        property string unit: ""
        property bool alternate: false
        Layout.fillWidth: true
        implicitHeight: Math.max(32, cells.implicitHeight + 8)
        color: alternate ? Theme.field : "transparent"
        RowLayout {
            id: cells
            x: 8
            width: parent.width - 16
            anchors.verticalCenter: parent.verticalCenter
            Body { text: tableRow.label; Layout.fillWidth: true; wrapMode: Text.Wrap }
            Body { visible: text !== ""; text: tableRow.reading; Layout.preferredWidth: 55 }
            Muted { visible: text !== ""; text: tableRow.unit; Layout.preferredWidth: 40 }
            Muted {
                text: tableRow.availability
                color: Theme.statusColor(text)
                Layout.preferredWidth: tableRow.reading ? 130 : 108
            }
        }
    }

    FolderDialog {
        id: folderPicker
        title: "Choose a recording directory"
        onAccepted: root.outputDirectory = root.backend.localPath(selectedFolder)
    }
    FileDialog {
        id: exportDialog
        property string source: ""
        fileMode: FileDialog.SaveFile
        title: source ? "Export session file" : "Export adapter trace"
        defaultSuffix: source.endsWith(".csv") ? "csv" : "txt"
        onAccepted: {
            if (source) root.backend.exportFile(source, selectedFile)
            else root.backend.exportTrace(selectedFile)
        }
    }
    function exportToFile(source) {
        backend.clearError()
        exportDialog.source = source
        exportDialog.selectedFile = backend.directoryUrl(outputDirectory + "/" +
            (source ? source.split("/").pop() : snapshot.demo ? "demo-adapter-trace.txt" : "adapter-trace.txt"))
        exportDialog.open()
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: root.compactNav ? 60 : 196
            color: Theme.sidebar
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.line }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: root.compactNav ? 8 : 12
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 10
                    Layout.bottomMargin: 18
                    Layout.leftMargin: root.compactNav ? 5 : 4
                    spacing: 9
                    Rectangle {
                        implicitWidth: 34; implicitHeight: 34; radius: 6
                        color: Theme.selected
                        Icon { anchors.centerIn: parent; name: "brand"; color: Theme.accent; width: 23; height: 23 }
                    }
                    Heading { visible: !root.compactNav; text: "AutoDiag"; font.pixelSize: 22 }
                }

                ScrollView {
                    id: navScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical.policy: ScrollBar.AlwaysOff
                    clip: true
                    ColumnLayout {
                        width: navScroll.availableWidth
                        spacing: 3
                        Repeater {
                            model: root.pages
                            delegate: Action {
                                required property int index
                                required property string modelData
                                Layout.fillWidth: true
                                Layout.topMargin: index === 8 ? 10 : 0
                                text: modelData
                                symbol: root.icons[index]
                                compact: root.compactNav
                                navigation: true
                                selected: root.page === index
                                onClicked: root.page = index
                                onActiveFocusChanged: {
                                    if (!activeFocus) return
                                    const view = navScroll.contentItem
                                    if (y < view.contentY) view.contentY = y
                                    else if (y + height > view.contentY + view.height)
                                        view.contentY = y + height - view.height
                                }
                            }
                        }
                    }
                }

                Divider { visible: !root.compactNav; Layout.topMargin: 8; Layout.bottomMargin: 12 }
                RowLayout {
                    visible: !root.compactNav
                    Layout.leftMargin: 6
                    Layout.bottomMargin: 5
                    Dot { color: Theme.muted }
                    Muted { text: "Read-only OBD-II" }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Pane {
                Layout.fillWidth: true
                padding: root.smallWorkspace ? 14 : 22
                bottomPadding: 14
                background: Rectangle {
                    color: Theme.background
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
                }
                RowLayout {
                    anchors.fill: parent
                    spacing: 10
                    Heading {
                        Layout.fillWidth: true
                        text: root.pages[root.page]
                        font.pixelSize: root.smallWorkspace ? 23 : Theme.title
                        elide: Text.ElideRight
                    }
                    Badge {
                        visible: root.snapshot.demo
                        text: "DEMO · simulated data"
                        tone: Theme.amber
                    }
                    RowLayout {
                        visible: !root.snapshot.demo || !root.snapshot.active
                        Dot { color: root.snapshot.active ? Theme.accent : Theme.muted }
                        Muted { text: root.snapshot.demo ? "Disconnected" : root.snapshot.connection }
                    }
                    Action {
                        text: root.snapshot.active || root.snapshot.busy ? "Disconnect" : "Connect"
                        primary: !root.snapshot.active && !root.snapshot.busy
                        onClicked: {
                            if (root.snapshot.active || root.snapshot.busy) root.backend.disconnectVehicle()
                            else root.page = 8
                        }
                    }
                }
            }
            Body {
                visible: root.snapshot.error.length > 0
                color: Theme.amber
                text: root.snapshot.error
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                Layout.margins: 12
            }

            ScrollView {
                id: viewport
                property alias contentY: flick.contentY
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                clip: true
                Flickable {
                    id: flick
                    contentWidth: width
                    contentHeight: pageLoader.height + 2 * pageLoader.x
                    boundsBehavior: Flickable.StopAtBounds
                    Loader {
                        id: pageLoader
                        x: root.smallWorkspace ? 14 : 22
                        y: x
                        width: parent.width - 2 * x
                        sourceComponent: [dashboard, diagnostics, sensors, graphs, freeze, readiness,
                                          recording, history, settings, consolePage][root.page]
                    }
                }
            }
        }
    }

    Component {
        id: dashboard
        ColumnLayout {
            spacing: Theme.gap
            RowLayout {
                spacing: Theme.gap
                Gauge { reading: root.snapshot.sensors[0]; implicitHeight: root.height < 720 ? 217 : 244; maximum: 8000; majorStep: 1000; minorStep: 250; scaleDivisor: 1000 }
                Gauge { reading: root.snapshot.sensors[1]; implicitHeight: root.height < 720 ? 217 : 244; maximum: 240; majorStep: 40; minorStep: 10; tone: Theme.blue }
            }
            GridLayout {
                columns: root.width < 770 ? 2 : 4
                columnSpacing: Theme.gap
                rowSpacing: Theme.gap
                Telemetry { sensor: 2; symbol: "temperature"; label: "Coolant" }
                Telemetry { sensor: 8; symbol: "fuel" }
                Telemetry { sensor: 3; symbol: "load"; label: "Engine load" }
                Telemetry { sensor: 23; symbol: "voltage"; label: "Module voltage" }
            }
            Trend {
                heading: "Engine speed trend"
                times: root.snapshot.times
                series: root.series(root.snapshot, [0])
                unit: "rpm"
                range: 20
                showStats: false
            }
            RowLayout {
                spacing: Theme.gap
                Block {
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    RowLayout {
                        Layout.fillWidth: true
                        Heading { text: "Diagnostic summary"; Layout.fillWidth: true }
                        Action { text: "View faults"; onClicked: root.page = 1 }
                    }
                    Divider {}
                    RowLayout {
                        Layout.fillWidth: true
                        Metric { label: "Confirmed"; value: root.snapshot.confirmedCount < 0 ? "—" : root.snapshot.confirmedCount }
                        Metric { label: "Pending"; value: root.snapshot.pendingCount < 0 ? "—" : root.snapshot.pendingCount }
                        Metric { label: "Permanent"; value: root.snapshot.permanentCount < 0 ? "—" : root.snapshot.permanentCount }
                    }
                    Muted {
                        visible: root.snapshot.scanIssues.length > 0
                        Layout.fillWidth: true
                        text: "Some diagnostic modes are unavailable."
                    }
                }
                Block {
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    RowLayout {
                        Layout.fillWidth: true
                        Heading { text: "Readiness"; Layout.fillWidth: true }
                        Action { text: "View monitors"; onClicked: root.page = 5 }
                    }
                    Divider {}
                    RowLayout {
                        Layout.fillWidth: true
                        Metric { label: "Complete"; value: root.snapshot.readiness.rows.length ? root.snapshot.readiness.complete : "—"; tone: Theme.accent }
                        Metric { label: "Incomplete"; value: root.snapshot.readiness.rows.length ? root.snapshot.readiness.incomplete : "—"; tone: Theme.amber }
                        Metric { label: "Unsupported"; value: root.snapshot.readiness.rows.length ? root.snapshot.readiness.unsupported : "—" }
                    }
                }
            }
        }
    }

    Component {
        id: diagnostics
        ColumnLayout {
            spacing: Theme.gap
            RowLayout {
                Layout.fillWidth: true
                Muted {
                    text: root.snapshot.scanTime ? "Last scan · " + root.dateText(root.snapshot.scanTime) : "Awaiting an ECU scan"
                    Layout.fillWidth: true
                }
                Action { text: "Rescan"; primary: true; enabled: root.snapshot.active; onClicked: root.backend.rescan() }
            }
            Repeater {
                model: root.snapshot.scanIssues
                delegate: Muted { required property string modelData; text: modelData; color: Theme.amber; Layout.fillWidth: true }
            }
            Block {
                visible: root.snapshot.faults.length === 0
                Body {
                    text: root.snapshot.scanTime ?
                          (root.snapshot.scanIssues.length ? "No fault codes returned by the available modes." : "No fault codes reported.") :
                          "Connect an adapter or start the demo in Settings."
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                }
            }
            Repeater {
                model: root.snapshot.faults.length
                delegate: Block {
                    id: fault
                    required property int index
                    readonly property var entry: root.snapshot.faults[index]
                    readonly property string faultKey: entry.code + " " + entry.status
                    readonly property bool expanded: root.expandedFault === faultKey
                    RowLayout {
                        Layout.fillWidth: true
                        Heading { text: fault.entry.code; font.family: Theme.mono }
                        Badge { text: fault.entry.status; tone: Theme.statusColor(text) }
                        Muted {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignRight
                            text: "Priority · " + fault.entry.priority
                        }
                        Action {
                            text: fault.expanded ? "Hide details" : "Inspect"
                            onClicked: root.expandedFault = fault.expanded ? "" : fault.faultKey
                        }
                    }
                    Body { text: fault.entry.description; Layout.fillWidth: true; wrapMode: Text.Wrap }
                    Divider { visible: fault.expanded }
                    Detail {
                        visible: fault.expanded
                        label: "ECU observations"
                        value: fault.entry.status + " fault code" +
                               (fault.entry.evidence ? "\n" + fault.entry.evidence : "\nNo additional supporting readings available.")
                    }
                    Detail {
                        visible: fault.expanded
                        label: "Possible causes"
                        value: (fault.entry.explanation ? fault.entry.explanation + "\n" : "") + fault.entry.causes
                    }
                    Detail { visible: fault.expanded && value !== ""; label: "Possible symptoms"; value: fault.entry.symptoms }
                    Detail { visible: fault.expanded; label: "Suggested inspection"; value: fault.entry.inspection }
                }
            }
        }
    }

    Component {
        id: sensors
        ColumnLayout {
            id: sensorPage
            readonly property var matches: {
                const query = root.sensorQuery.trim().toLowerCase()
                return root.snapshot.sensors.map((_, index) => index).filter(index => {
                    const entry = root.snapshot.sensors[index]
                    return (entry.label + " " + entry.unit + " " + entry.status).toLowerCase().includes(query)
                })
            }
            spacing: Theme.gap
            RowLayout {
                Layout.fillWidth: true
                Icon { name: "search" }
                Field {
                    Layout.fillWidth: true
                    placeholderText: "Search sensors"
                    Accessible.name: placeholderText
                    text: root.sensorQuery
                    onTextEdited: root.sensorQuery = text
                }
                Action { text: "Open graphs (" + root.graphSensors.length + ")"; onClicked: root.page = 3 }
            }
            Block {
                spacing: 0
                component Cells: RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    property alias label: labelCell.text
                    property alias reading: readingCell.text
                    property alias units: unitCell.text
                    property alias status: statusCell.text
                    property alias tone: statusCell.color
                    property alias graphControl: graphCell.data
                    property bool header: false
                    Body { id: labelCell; Layout.fillWidth: true; wrapMode: Text.Wrap }
                    Muted { id: readingCell; Layout.preferredWidth: 54; horizontalAlignment: Text.AlignRight }
                    Muted { id: unitCell; Layout.preferredWidth: 50 }
                    Muted { id: statusCell; Layout.preferredWidth: 90 }
                    Item {
                        id: graphCell
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 28
                        Muted { anchors.centerIn: parent; visible: parent.parent.header; text: "Graph" }
                    }
                }
                Cells { header: true; Layout.leftMargin: 8; Layout.rightMargin: 8; label: "Sensor"; reading: "Value"; units: "Unit"; status: "Availability" }
                Divider {}
                Repeater {
                    model: sensorPage.matches.length
                    delegate: Rectangle {
                        id: sensor
                        required property int index
                        readonly property int sensorIndex: sensorPage.matches[index] ?? 0
                        readonly property var entry: root.snapshot.sensors[sensorIndex]
                        Layout.fillWidth: true
                        implicitHeight: Math.max(33, sensorCells.implicitHeight + 4)
                        color: index % 2 === 0 ? Theme.field : "transparent"
                        Cells {
                            id: sensorCells
                            x: 8
                            width: parent.width - 16
                            anchors.verticalCenter: parent.verticalCenter
                            label: sensor.entry.label
                            reading: sensor.entry.value
                            units: sensor.entry.unit
                            status: sensor.entry.status
                            tone: Theme.statusColor(status)
                            graphControl: Toggle {
                                anchors.centerIn: parent
                                checked: root.graphSensors.includes(sensor.sensorIndex)
                                Accessible.name: "Graph " + sensor.entry.label
                                onToggled: root.toggleSensor(sensor.sensorIndex)
                            }
                        }
                        HoverHandler { id: sensorHover }
                        ToolTip.visible: sensorHover.hovered && sensor.entry.reason.length > 0
                        ToolTip.text: sensor.entry.reason
                    }
                }
                Muted {
                    visible: sensorPage.matches.length === 0
                    text: "No matching sensors."
                    Layout.topMargin: 12
                }
            }
            Muted { text: "Series that share a unit can be graphed together."; Layout.fillWidth: true }
        }
    }

    Component {
        id: graphs
        ColumnLayout {
            spacing: Theme.gap
            Block {
                RowLayout {
                    Layout.fillWidth: true
                    Select {
                        id: sensorSelect
                        Layout.fillWidth: true
                        Accessible.name: "Sensor to graph"
                        model: root.sensorLabels
                        currentIndex: root.sensorCandidate
                        onActivated: root.sensorCandidate = currentIndex
                    }
                    Action {
                        text: sensorSelect.currentIndex >= 0 && root.graphSensors.includes(sensorSelect.currentIndex) ? "Remove series" : "Add series"
                        enabled: sensorSelect.currentIndex >= 0
                        onClicked: root.toggleSensor(sensorSelect.currentIndex)
                    }
                    Action { text: "Live sensors"; onClicked: root.page = 2 }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Select {
                        Accessible.name: "Time range"
                        model: root.graphRanges.map(range => range + " s")
                        currentIndex: root.graphRanges.indexOf(root.timeRange)
                        onActivated: root.timeRange = root.graphRanges[currentIndex]
                    }
                    Action {
                        text: "Zoom in"
                        enabled: root.timeRange > root.graphRanges[0]
                        onClicked: root.timeRange = root.graphRanges[root.graphRanges.indexOf(root.timeRange) - 1]
                    }
                    Action {
                        text: "Zoom out"
                        enabled: root.timeRange < root.graphRanges[root.graphRanges.length - 1]
                        onClicked: root.timeRange = root.graphRanges[root.graphRanges.indexOf(root.timeRange) + 1]
                    }
                    Item { Layout.fillWidth: true }
                    Action {
                        text: root.pausedData ? "Resume" : "Pause"
                        enabled: root.pausedData !== null || root.snapshot.sampleCount > 0
                        onClicked: root.pausedData = root.pausedData ? null : root.snapshot
                    }
                }
                Muted {
                    Layout.fillWidth: true
                    text: (root.pausedData ? "Paused view · " : "") +
                          "Series share a unit. Selecting a different unit starts a new plot."
                }
            }
            Trend {
                heading: "Sensor trends"
                times: root.graphSnapshot.times
                series: root.series(root.graphSnapshot, root.graphSensors)
                unit: root.graphUnit
                range: root.timeRange
            }
            Muted { text: "Time is relative to the latest plotted sample. Gaps indicate missing readings." }
        }
    }

    Component {
        id: freeze
        ColumnLayout {
            spacing: Theme.gap
            Block {
                Heading { text: "Frame 0" }
                Muted {
                    Layout.fillWidth: true
                    text: root.snapshot.freeze.available ? "ECU snapshot captured when the fault was detected."
                          : root.snapshot.freeze.status || "No freeze-frame data received."
                }
                Repeater {
                    model: root.snapshot.freeze.codes
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        Badge { text: modelData.code; tone: Theme.amber }
                        Body { text: modelData.description; wrapMode: Text.Wrap; Layout.fillWidth: true }
                        Action { text: "View faults"; onClicked: root.page = 1 }
                    }
                }
                Muted {
                    visible: root.snapshot.freeze.available && root.snapshot.freeze.codes.length === 0
                    text: "No triggering fault code reported."
                }
            }
            Block {
                visible: root.snapshot.freeze.available
                Heading { text: "Captured readings" }
                Divider {}
                Repeater {
                    model: root.snapshot.freeze.rows
                    delegate: TableRow {
                        required property int index
                        required property var modelData
                        label: modelData.label
                        reading: modelData.value
                        unit: modelData.unit
                        availability: modelData.status
                        alternate: index % 2 === 0
                    }
                }
            }
        }
    }

    Component {
        id: readiness
        ColumnLayout {
            spacing: Theme.gap
            Block {
                RowLayout {
                    Layout.fillWidth: true
                    Heading { text: "Monitors since clearing"; Layout.fillWidth: true }
                    Badge { text: root.snapshot.readiness.complete + " complete"; tone: Theme.accent }
                    Badge { text: root.snapshot.readiness.incomplete + " incomplete"; tone: Theme.amber }
                }
                Muted {
                    visible: root.snapshot.readiness.controllers.length === 0
                    text: "Awaiting an ECU readiness response."
                }
                Repeater {
                    model: root.snapshot.readiness.controllers
                    delegate: ColumnLayout {
                        id: controller
                        required property int index
                        required property string modelData
                        Layout.fillWidth: true
                        spacing: 2
                        Divider {}
                        Body {
                            text: (root.snapshot.readiness.controllers.length > 1 ? "Response " +
                                (controller.index + 1) + " · " : "") + controller.modelData
                            Layout.topMargin: 6
                            Layout.bottomMargin: 5
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                        }
                        Repeater {
                            model: root.snapshot.readiness.rows.filter(row => row.ecu === controller.index + 1)
                            delegate: TableRow {
                                required property int index
                                required property var modelData
                                label: modelData.label
                                availability: modelData.status.charAt(0).toUpperCase() + modelData.status.slice(1)
                                alternate: index % 2 === 0
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: recording
        ColumnLayout {
            spacing: Theme.gap
            Block {
                RowLayout {
                    Layout.fillWidth: true
                    Heading { text: "Session capture"; Layout.fillWidth: true }
                    Dot { color: root.snapshot.recording ? Theme.rose : Theme.muted }
                    Muted { text: root.snapshot.recording ? "Recording" : "Idle" }
                }
                Divider {}
                RowLayout {
                    Layout.fillWidth: true
                    Metric { label: "Elapsed time"; value: root.elapsed(root.snapshot.elapsed) }
                    Metric { label: "Collected samples"; value: String(root.snapshot.recorded) }
                }
            }
            Block {
                Heading { text: "Output directory" }
                RowLayout {
                    Layout.fillWidth: true
                    Field {
                        Layout.fillWidth: true
                        enabled: !root.snapshot.recording
                        text: root.outputDirectory
                        Accessible.name: "Recording directory"
                        onEditingFinished: root.outputDirectory = text
                    }
                    Action {
                        text: "Browse"
                        symbol: "folder"
                        enabled: !root.snapshot.recording
                        onClicked: {
                            folderPicker.currentFolder = root.backend.directoryUrl(root.outputDirectory)
                            folderPicker.open()
                        }
                    }
                }
                Muted { text: "Saves a CSV and diagnostic report."; Layout.fillWidth: true }
                RowLayout {
                    Action {
                        text: "Start recording"
                        primary: true
                        enabled: root.snapshot.active && !root.snapshot.recording
                        onClicked: root.backend.startRecording(root.outputDirectory)
                    }
                    Action {
                        text: "Stop and save"
                        enabled: root.snapshot.recording
                        onClicked: root.backend.stopRecording()
                    }
                }
                Muted { visible: text !== ""; text: root.snapshot.output; Layout.fillWidth: true }
            }
        }
    }

    Component {
        id: history
        ColumnLayout {
            spacing: Theme.gap
            RowLayout {
                Layout.fillWidth: true
                Muted { text: root.outputDirectory; Layout.fillWidth: true }
                Action { text: "Refresh"; onClicked: root.refreshSessions() }
            }
            Block {
                visible: root.sessionGroups.length === 0
                Body { Layout.fillWidth: true; wrapMode: Text.Wrap; text: "No saved sessions in this directory." }
            }
            Repeater {
                model: root.sessionGroups
                delegate: Block {
                    id: session
                    required property var modelData
                    RowLayout {
                        Layout.fillWidth: true
                        Heading { text: session.modelData.label; Layout.fillWidth: true; wrapMode: Text.Wrap }
                        Badge { visible: session.modelData.demo; text: "DEMO"; tone: Theme.amber }
                    }
                    Muted {
                        Layout.fillWidth: true
                        text: (session.modelData.duration ? Number(session.modelData.duration).toFixed(1) + " s" : "Duration unavailable") +
                              (session.modelData.samples ? " · " + session.modelData.samples + " samples" : "")
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Action { visible: session.modelData.report !== ""; text: "Preview report"; onClicked: session.showPreview(session.modelData.report) }
                        Action { visible: session.modelData.csv !== ""; text: "Preview CSV"; onClicked: session.showPreview(session.modelData.csv) }
                        Action { visible: session.modelData.csv !== ""; text: "Export CSV"; onClicked: root.exportToFile(session.modelData.csv) }
                        Action { visible: session.modelData.report !== ""; text: "Export report"; onClicked: root.exportToFile(session.modelData.report) }
                    }
                    function showPreview(file) {
                        root.previewName = file.split("/").pop()
                        root.preview = root.backend.review(file)
                        previewDialog.open()
                    }
                }
            }
        }
    }

    Dialog {
        id: previewDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(root.width - 40, 940)
        height: Math.min(root.height - 40, 640)
        modal: true
        title: root.previewName
        standardButtons: Dialog.Close
        background: Rectangle { color: Theme.panel; border.color: Theme.line; radius: Theme.radius }
        ScrollView {
            contentWidth: availableWidth
            clip: true
            TextArea {
                text: root.preview
                textFormat: TextEdit.PlainText
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                color: Theme.ink
                font.family: Theme.mono
            }
        }
    }

    Component {
        id: settings
        ColumnLayout {
            spacing: Theme.gap
            Block {
                Heading { text: "Serial adapter" }
                Divider {}
                Detail { label: "Vehicle access"; value: "Read-only OBD-II" }
                Muted { text: "Serial device path" }
                RowLayout {
                    Layout.fillWidth: true
                    Select {
                        id: serial
                        Layout.fillWidth: true
                        editable: true
                        model: root.backend.ports
                        editText: root.serialPath
                        Accessible.name: "Serial device path"
                        onEditTextChanged: if (activeFocus) root.serialPath = editText
                        onActivated: root.serialPath = currentText
                    }
                    Action { text: "Refresh ports"; onClicked: root.backend.refreshPorts() }
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 16
                    rowSpacing: 8
                    Body { text: "Baud rate"; Layout.fillWidth: true }
                    Select {
                        model: ["9600", "38400", "115200"]
                        Layout.preferredWidth: 144
                        currentIndex: root.baudIndex
                        Accessible.name: "Baud rate"
                        onActivated: root.baudIndex = currentIndex
                    }
                    Body { text: "Timeout (ms)" }
                    Stepper {
                        from: 1; to: 60000; value: root.timeoutMs
                        Accessible.name: "Timeout in milliseconds"
                        onValueModified: root.timeoutMs = value
                    }
                    Body { text: "Sample delay (ms)" }
                    Stepper {
                        from: 1; to: 60000; value: root.intervalMs
                        Accessible.name: "Sample delay in milliseconds"
                        onValueModified: root.intervalMs = value
                    }
                }
                Action {
                    text: "Connect adapter"
                    primary: true
                    enabled: !root.snapshot.active && !root.snapshot.busy
                    onClicked: root.backend.connectVehicle(serial.editText, [9600, 38400, 115200][root.baudIndex],
                                                           root.timeoutMs, root.intervalMs, false)
                }
            }
            Block {
                Heading { text: "Inspection guidance" }
                Toggle {
                    text: "Use GM-specific guidance"
                    checked: root.gm
                    onToggled: { root.gm = checked; root.backend.setGm(checked) }
                }
            }
            Block {
                Heading { text: "Simulation" }
                Muted { text: "Use synthetic readings and fault codes without a serial adapter."; Layout.fillWidth: true }
                Action { text: "Start simulated demo"; onClicked: root.backend.demo() }
            }
        }
    }

    Component {
        id: consolePage
        ColumnLayout {
            id: consoleLayout
            readonly property var lines: {
                const query = root.traceQuery.trim().toLowerCase()
                return root.snapshot.trace.split("\n").filter(line => line &&
                    (root.traceDirection === 0 || line.startsWith(root.traceDirection === 1 ? "TX " : "RX ")) &&
                    line.toLowerCase().includes(query))
            }
            spacing: Theme.gap
            RowLayout {
                Layout.fillWidth: true
                Icon { name: "search" }
                Field {
                    Layout.fillWidth: true
                    placeholderText: "Search adapter trace"
                    Accessible.name: placeholderText
                    text: root.traceQuery
                    onTextEdited: root.traceQuery = text
                }
                Select {
                    Accessible.name: "Traffic direction"
                    model: ["All traffic", "TX only", "RX only"]
                    currentIndex: root.traceDirection
                    onActivated: root.traceDirection = currentIndex
                }
                Action { text: "Export trace"; enabled: root.snapshot.trace.length > 0; onClicked: root.exportToFile("") }
            }
            Block {
                RowLayout {
                    Layout.fillWidth: true
                    Heading { text: "Adapter traffic"; Layout.fillWidth: true }
                    Badge { text: "TX · sent"; tone: Theme.blue }
                    Badge { text: "RX · received"; tone: Theme.accent }
                }
                Muted {
                    visible: consoleLayout.lines.length === 0
                    Layout.fillWidth: true
                    text: root.snapshot.trace.length ? "No matching entries." : root.snapshot.demo ?
                        "The demo uses synthetic readings and generates no serial traffic." : "No adapter traffic captured."
                }
                ScrollView {
                    id: traceView
                    Layout.fillWidth: true
                    Layout.preferredHeight: 395
                    visible: consoleLayout.lines.length > 0
                    contentWidth: availableWidth
                    clip: true
                    TextArea {
                        readOnly: true
                        selectByMouse: true
                        textFormat: TextEdit.RichText
                        font.family: Theme.mono
                        font.pixelSize: Theme.small
                        wrapMode: TextEdit.WrapAnywhere
                        text: consoleLayout.lines.map(line => {
                            const safe = line.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
                            return '<span style="color:' + (line.startsWith("TX ") ? Theme.blue : Theme.accent) +
                                ';">' + safe + '</span>'
                        }).join("<br>")
                        background: Rectangle { color: Theme.field; border.color: Theme.line; radius: Theme.radius }
                    }
                }
                Muted { text: "Export saves the full retained trace."; visible: root.snapshot.trace.length > 0 }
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
