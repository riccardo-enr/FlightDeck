pragma Singleton
import QtQuick

// items.cpp repeats the colours it draws with.
QtObject {
    readonly property color back: "#0b0d10"
    readonly property color surface: "#111418"
    readonly property color raised: "#1b2027"
    readonly property color line: "#262c34"
    readonly property color text: "#eef1f4"
    readonly property color muted: "#8b95a1"
    readonly property color accent: "#4cc9f0" // the vehicle, and run A
    readonly property color warm: "#ffb224"   // predictions, run B, and anything to look at
    readonly property color violet: "#b48cff" // samples and the solver
    readonly property color good: "#5bd6a0"
    readonly property color bad: "#ff6b62"

    function fixed(value, digits) { return value === undefined || value === null || isNaN(value) ? "–" : value.toFixed(digits) }
    function clock(seconds) {
        const s = Math.max(0, seconds)
        return Math.floor(s / 60) + ":" + (s % 60).toFixed(1).padStart(4, "0")
    }
}
