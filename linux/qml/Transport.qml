import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FlightDeck

RowLayout {
    id: root
    spacing: 10

    function clock(seconds) {
        const s = Math.max(0, seconds)
        return Math.floor(s / 60).toString().padStart(2, "0") + ":" + (s % 60).toFixed(1).padStart(4, "0")
    }

    Pill {
        implicitWidth: 104
        text: Session.playing ? "Pause" : Session.live ? "Go live" : "Play"
        tint: "#38dbff"
        checked: true
        onClicked: Session.playing = !Session.playing
    }
    Mono { text: root.clock(Session.cursor - Session.start); font.pixelSize: 14 }
    Slider {
        id: slider
        Layout.fillWidth: true
        from: Session.start
        to: Math.max(Session.end, Session.start + 0.001)
        onMoved: Session.cursor = value
        Accessible.name: "Time"
        Binding { target: slider; property: "value"; value: Session.cursor; when: !slider.pressed }
        background: Rectangle {
            x: slider.leftPadding
            y: slider.height / 2 - 3
            width: slider.availableWidth
            height: 6
            radius: 3
            color: "#1d2835"
            Rectangle {
                visible: Session.hasSegment
                readonly property real scaleX: parent.width / (slider.to - slider.from)
                x: (Session.segmentStart - slider.from) * scaleX
                width: Math.max(3, (Session.segmentEnd - Session.segmentStart) * scaleX)
                height: 6
                color: "#38dbff"
                opacity: 0.6
            }
        }
        handle: Rectangle {
            x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
            y: slider.height / 2 - height / 2
            width: 16; height: 16; radius: 8
            color: slider.visualFocus ? "#38dbff" : "white"
        }
    }
    Mono { text: root.clock(Session.end - Session.start); color: "#91a6ba"; font.pixelSize: 14 }
    Repeater {
        model: [10, 20, 60, 300]
        Pill {
            required property int modelData
            text: modelData < 60 ? modelData + " s" : modelData / 60 + " min"
            checked: Session.window === modelData
            tint: checked ? "#38dbff" : "#91a6ba"
            onClicked: Session.window = modelData
            Accessible.name: "Show " + text
        }
    }
}
