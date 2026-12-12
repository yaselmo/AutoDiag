import QtQuick
import QtQuick.Shapes

Item {
    id: icon
    property string name
    property color color: Theme.muted
    implicitWidth: 20
    implicitHeight: 20
    readonly property var paths: ({
        brand: "M3 8l4-4h10l4 4v8l-4 4H7l-4-4z M5 12h4l2-4 2 8 2-4h4",
        dashboard: "M3 3h7v7H3z M14 3h7v7h-7z M3 14h7v7H3z M14 14h7v7h-7z",
        fault: "M12 3l10 17H2z M12 9v5 M12 17v1",
        sensors: "M2 12h5l3-8 4 16 3-8h5",
        graphs: "M3 3v18h18 M6 15l5-6 4 3 6-7",
        frame: "M9 3H3v6 M15 3h6v6 M21 15v6h-6 M9 21H3v-6 M8 12h8 M12 8v8",
        ready: "M8 5H4v16h16V5h-4 M8 3h8v5H8z M8 14l3 3 5-5",
        record: "M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18z M12 9a3 3 0 1 0 0 6a3 3 0 1 0 0-6z",
        history: "M3 12a9 9 0 1 1 3 7 M3 5v7h7 M12 7v5l4 2",
        settings: "M4 5h16 M4 12h16 M4 19h16 M8 3v4 M15 10v4 M9 17v4",
        console: "M3 4h18v16H3z M6 8l4 4-4 4 M12 16h5",
        temperature: "M10 14V5a2 2 0 0 1 4 0v9a4 4 0 1 1-4 0z M12 9v8",
        fuel: "M4 21V4h10v17 M2 21h14 M4 11h10 M14 13h2l1 1v3a2 2 0 0 0 4 0v-6l-3-4",
        load: "M3 19h18 M6 16v-4 M12 16V8 M18 16V4",
        voltage: "M13 2L5 14h6l-1 8 9-12h-7z",
        search: "M10 4a6 6 0 1 0 0 12a6 6 0 1 0 0-12z M15 15l5 5",
        chevron: "M6 9l6 6 6-6",
        folder: "M3 6h7l2 2h9v12H3z"
    })

    Shape {
        width: 24
        height: 24
        transform: Scale { xScale: icon.width / 24; yScale: icon.height / 24 }
        ShapePath {
            strokeWidth: 1.55
            strokeColor: icon.color
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: icon.paths[icon.name] || "" }
        }
    }
}
