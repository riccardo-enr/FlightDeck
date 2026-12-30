import QtQuick
import QtQuick.Layouts
import FlightDeck

Rectangle {
    id: root
    implicitHeight: 92
    radius: 12
    color: Theme.surface

    ColumnLayout {
        anchors { fill: parent; margins: 10; leftMargin: 14; rightMargin: 14 }
        spacing: 8
        RowLayout {
            spacing: 8
            Row { // a RowLayout does not make room when the speeds appear
                spacing: 10
                Btn {
                    implicitWidth: 84
                    primary: !Session.playing
                    text: Session.playing ? "Pause" : Session.live ? "Go live" : "Play"
                    onClicked: Session.playing = !Session.playing
                }
                Mono { text: Theme.clock(Session.cursor - Session.start); font.pixelSize: 15; anchors.verticalCenter: parent.verticalCenter }
                Mono { text: "/ " + Theme.clock(Session.end - Session.start); color: Theme.muted; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter }
                Row {
                    visible: !Session.live
                    spacing: 2
                    Repeater {
                        model: [0.25, 1, 4]
                        Btn {
                            required property real modelData
                            text: modelData + "×"
                            quiet: true
                            checked: Session.speed === modelData
                            tint: checked ? Theme.text : Theme.muted
                            onClicked: Session.speed = modelData
                            Accessible.name: "Play at " + text
                        }
                    }
                }
            }
            Item { Layout.fillWidth: true }
            Text { text: "Show"; color: Theme.muted; font.pixelSize: 13 }
            Row {
                spacing: 2
                Repeater {
                    model: [5, 20, 60, 300]
                    Btn {
                        required property int modelData
                        text: modelData < 60 ? modelData + " s" : modelData / 60 + " min"
                        quiet: true
                        checked: Session.window === modelData
                        tint: checked ? Theme.text : Theme.muted
                        onClicked: Session.window = modelData
                        Accessible.name: "Show " + text
                    }
                }
            }
        }
        TimelineItem {
            id: strip
            Layout.fillWidth: true
            Layout.fillHeight: true
            Accessible.name: "Whole flight"
            MouseArea {
                anchors.fill: parent
                preventStealing: true
                onPressed: mouse => { Session.playing = false; Session.cursor = strip.timeAt(mouse.x) }
                onPositionChanged: mouse => { Session.cursor = strip.timeAt(mouse.x) }
            }
        }
    }
}
