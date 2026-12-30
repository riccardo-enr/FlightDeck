import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FlightDeck

// What to look at: a live source or a recording, a vehicle in it, and its notable moments.
Rectangle {
    id: root
    signal openRequested()
    signal momentChosen()
    readonly property var sourceNames: ({ ros: "ROS 2", mavlink: "MAVLink", demo: "Simulation" })
    readonly property var kindColors: [Theme.warm, Theme.violet, Theme.muted, Theme.muted]
    color: Theme.surface

    function go(t) {
        Session.playing = false
        Session.cursor = t
        momentChosen()
    }
    // Next or previous moment from the cursor.
    function step(direction) {
        const near = Session.events.filter(e => direction > 0 ? e.t > Session.cursor + 0.01 : e.t < Session.cursor - 0.01)
        if (near.length) go(near[direction > 0 ? 0 : near.length - 1].t)
    }

    component Heading: Text {
        color: Theme.muted
        font.pixelSize: 12
        Layout.leftMargin: 10
        Layout.topMargin: 16
        Layout.bottomMargin: 2
    }
    component Entry: AbstractButton {
        id: entry
        property color dot: "transparent"
        property string note: ""
        property bool closable: false
        signal closed()
        Layout.fillWidth: true
        implicitHeight: 32
        hoverEnabled: true
        contentItem: RowLayout {
            spacing: 9
            Rectangle { Layout.leftMargin: 10; implicitWidth: 7; implicitHeight: 7; radius: 4; color: entry.dot }
            Text {
                Layout.fillWidth: true
                text: entry.text
                color: entry.checked ? Theme.text : "#c3cad2"
                font { pixelSize: 13; weight: entry.checked ? Font.DemiBold : Font.Normal }
                elide: Text.ElideMiddle
            }
            Mono { text: entry.note; color: Theme.muted; font.pixelSize: 11; Layout.rightMargin: entry.closable ? 26 : 10 }
        }
        background: Rectangle {
            radius: 7
            color: entry.checked ? "#222931" : entry.hovered ? "#181d23" : "transparent"
            border.width: entry.visualFocus ? 2 : 0
            border.color: Theme.accent
        }
        Btn {
            visible: entry.closable && (entry.hovered || hovered || visualFocus)
            anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter }
            implicitHeight: 24; implicitWidth: 24
            leftPadding: 0; rightPadding: 0
            quiet: true
            text: "×"
            Accessible.name: "Close " + entry.text
            onClicked: entry.closed()
        }
    }

    ColumnLayout {
        anchors { fill: parent; margins: 10 }
        spacing: 2

        RowLayout {
            Layout.leftMargin: 4
            Layout.topMargin: 4
            spacing: 9
            Image { source: "../packaging/flightdeck.svg"; sourceSize: Qt.size(26, 26) }
            Text { text: "FlightDeck"; color: Theme.text; font { pixelSize: 17; bold: true } }
            Mono { text: Qt.application.version; color: Theme.muted; Layout.topMargin: 4 }
        }
        Text {
            visible: Session.project !== ""
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.topMargin: 6
            text: Session.project + " · " + Session.task
            color: Theme.muted
            font.pixelSize: 13
            elide: Text.ElideRight
        }

        Heading { text: "Live" }
        Repeater {
            model: Session.sources
            Entry {
                required property string modelData
                readonly property bool listening: Session.source === modelData
                text: root.sourceNames[modelData]
                checked: listening && Session.live
                dot: !listening ? Theme.line : Session.live && !Session.vehicles.length ? Theme.warm : Theme.good
                note: modelData === "mavlink" ? "UDP " + Session.mavlinkPort
                      : modelData === "ros" && Session.domain >= 0 ? "domain " + Session.domain : ""
                onClicked: { Session.source = modelData; Session.run = 0 }
            }
        }

        RowLayout {
            Heading { text: "Recordings"; Layout.fillWidth: true }
            Btn {
                Layout.topMargin: 12
                implicitHeight: 24
                quiet: true
                text: Session.loading ? "Opening…" : "Open…"
                tint: Theme.accent
                enabled: !Session.loading
                onClicked: root.openRequested()
            }
        }
        Text {
            visible: Session.runs.length < 2
            Layout.leftMargin: 10
            text: "Drop files here"
            color: Theme.muted
            font.pixelSize: 13
        }
        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 170)
            clip: true
            model: Session.runs.slice(1)
            delegate: RowLayout {
                required property int index
                required property string modelData
                width: ListView.view.width
                Entry {
                    text: modelData
                    checked: Session.run === index + 1
                    dot: checked ? Theme.accent : Theme.line
                    closable: true
                    onClicked: Session.run = index + 1
                    onClosed: Session.closeRun(index + 1)
                }
            }
        }

        Heading { text: "Vehicles"; visible: Session.vehicles.length > 1 }
        Repeater {
            model: Session.vehicles.length > 1 ? Session.vehicles : []
            Entry {
                required property int index
                required property string modelData
                text: modelData
                checked: Session.vehicle === index
                dot: checked ? Theme.accent : "#2f7f99"
                onClicked: Session.vehicle = index
            }
        }

        Heading { text: "Moments"; visible: Session.vehicles.length > 0 }
        Text {
            visible: Session.vehicles.length > 0 && !Session.events.length
            Layout.leftMargin: 10
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: "Error peaks, slow solves and mode changes will be listed here."
            color: Theme.muted
            font.pixelSize: 12
        }
        ListView {
            id: moments
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: Session.events
            ScrollBar.vertical: ScrollBar { policy: moments.contentHeight > moments.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
            delegate: RowLayout {
                required property var modelData
                width: ListView.view.width
                Entry {
                    text: modelData.label
                    dot: root.kindColors[modelData.kind]
                    note: Theme.clock(modelData.t - Session.start)
                    onClicked: root.go(modelData.t)
                }
            }
        }

        Btn {
            Layout.fillWidth: true
            implicitHeight: 36
            visible: Session.live && Session.canRecord
            text: Session.recording ? "■  Stop recording" : "●  Record"
            tint: Theme.bad
            checked: Session.recording
            onClicked: Session.toggleRecording()
        }
    }
    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.line }
}
