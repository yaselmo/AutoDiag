pragma Singleton
import QtQuick

QtObject {
    readonly property color background: "#15191e"
    readonly property color sidebar: "#191e24"
    readonly property color panel: "#1e242c"
    readonly property color field: "#171c22"
    readonly property color hover: "#292f38"
    readonly property color selected: "#25383a"
    readonly property color line: "#333d48"
    readonly property color ink: "#edf1f5"
    readonly property color muted: "#a8b4c1"
    readonly property color accent: "#82c8ba"
    readonly property color blue: "#91b7db"
    readonly property color amber: "#e4bf84"
    readonly property color rose: "#d99d9b"
    readonly property int small: 12
    readonly property int body: 14
    readonly property int heading: 17
    readonly property int title: 29
    readonly property int gap: 12
    readonly property int inset: 16
    readonly property int radius: 7
    readonly property string mono: "monospace"
    readonly property var seriesColors: [accent, blue, amber, rose, "#b5add5", "#c6cf93"]

    function statusColor(status) {
        switch (status.toLowerCase()) {
        case "live": case "complete": case "captured": return accent
        case "pending": case "incomplete": case "stale": return amber
        case "confirmed": return rose
        case "permanent": return blue
        default: return muted
        }
    }
}
