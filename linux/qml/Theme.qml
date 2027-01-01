pragma Singleton
import QtQuick

// items.cpp repeats the colours it draws with.
QtObject {
    // Neutral greys for the window. Colour is for data, and for what needs attention.
    readonly property color back: "#2a2a2a"
    readonly property color surface: "#232323"
    readonly property color plot: "#161616"
    readonly property color raised: "#383838"
    readonly property color selected: "#4a4a4a"
    readonly property color line: "#474747"
    readonly property color text: "#e6e6e6"
    readonly property color muted: "#a3a3a3"
    readonly property color accent: "#f5d142" // the vehicle, and run A
    readonly property color second: "#56b4e9" // run B
    readonly property color predicted: "#e58ac0"
    readonly property color violet: "#9a8fd0" // samples and the solver
    readonly property color warm: "#ff7f50"   // anything to look at
    readonly property color good: "#58b07a"
    readonly property color bad: "#f0574c"

    function fixed(value, digits) { return value === undefined || value === null || isNaN(value) ? "–" : value.toFixed(digits) }
    function clock(seconds) {
        const s = Math.max(0, seconds)
        return Math.floor(s / 60) + ":" + (s % 60).toFixed(1).padStart(4, "0")
    }
}
