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

    component Heading: Rectangle {
        property string text
        Layout.fillWidth: true
        Layout.topMargin: 8
        implicitHeight: 24
        color: Theme.back
        Rectangle { width: parent.width; height: 1; color: Theme.line }
        Text { anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter } text: parent.text; color: Theme.muted; font.pixelSize: 12 }
    }
    component Entry: AbstractButton {
        id: entry
        property color mark: "transparent" // as on the timeline
        property string note: ""
        property color noteColor: Theme.muted
        property bool closable: false
        signal closed()
        Layout.fillWidth: true
        implicitHeight: 24
        hoverEnabled: true
        contentItem: RowLayout {
            spacing: 6
            Text { visible: entry.mark.a > 0; Layout.leftMargin: 10; text: "▼"; color: entry.mark; font.pixelSize: 8 }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: entry.mark.a > 0 ? 0 : 10
                text: entry.text
                color: Theme.text
                font.pixelSize: 12
                elide: Text.ElideMiddle
            }
            Mono { text: entry.note; color: entry.noteColor; font.pixelSize: 11; Layout.rightMargin: entry.closable ? 26 : 10 }
        }
        background: Rectangle {
            color: entry.checked ? Theme.selected : entry.hovered ? Theme.raised : "transparent"
            border.width: entry.visualFocus ? 2 : 0
            border.color: Theme.text
        }
        Btn {
            visible: entry.closable && (entry.hovered || hovered || visualFocus)
            anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter }
            implicitHeight: 20; implicitWidth: 20
            leftPadding: 0; rightPadding: 0
            quiet: true
            text: "×"
            Accessible.name: "Close " + entry.text
            onClicked: entry.closed()
        }
    }

    ColumnLayout {
        anchors { fill: parent; rightMargin: 1 }
        spacing: 0

        RowLayout {
            Layout.leftMargin: 10
            Layout.preferredHeight: 34
            spacing: 7
            Text { text: "FlightDeck"; color: Theme.text; font { pixelSize: 13; weight: Font.DemiBold } }
            Mono { text: Qt.application.version; color: Theme.muted; font.pixelSize: 11 }
        }
        // The current project, and a menu of the recent ones.
        Choice {
            visible: count > 0
            enabled: !Session.recording
            Layout.fillWidth: true
            Layout.leftMargin: 6
            Layout.rightMargin: 6
            model: Session.recentProjects
            displayText: Session.project ? Session.project + " · " + Session.task : "Recent projects"
            Accessible.name: "Project"
            onActivated: index => {
                Session.openRecentProject(index)
                currentIndex = 0 // the newest, also after a refused switch
            }
        }

        Heading { text: "Live" }
        Repeater {
            model: Session.sources
            Entry {
                required property string modelData
                readonly property bool listening: Session.source === modelData
                text: root.sourceNames[modelData]
                checked: listening && Session.live
                readonly property bool waiting: checked && !Session.vehicles.length
                noteColor: waiting ? Theme.warm : Theme.muted
                note: waiting ? "no data" : modelData === "mavlink" ? "UDP " + Session.mavlinkPort
                      : modelData === "ros" && Session.domain >= 0 ? "domain " + Session.domain : ""
                onClicked: { Session.source = modelData; Session.run = 0 }
            }
        }

        Heading {
            text: "Recordings"
            Btn {
                anchors { right: parent.right; rightMargin: 2; verticalCenter: parent.verticalCenter }
                implicitHeight: 20
                quiet: true
                text: Session.loading ? "Opening…" : "Open…"
                enabled: !Session.loading
                onClicked: root.openRequested()
            }
        }
        Text {
            visible: Session.runs.length < 2
            Layout.leftMargin: 10
            Layout.topMargin: 5
            text: "Drop files here"
            color: Theme.muted
            font.pixelSize: 12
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
                onClicked: Session.vehicle = index
            }
        }

        Heading { text: "Moments"; visible: Session.vehicles.length > 0 }
        Text {
            visible: Session.vehicles.length > 0 && !Session.events.length
            Layout.margins: 10
            Layout.topMargin: 5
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
                    mark: root.kindColors[modelData.kind]
                    note: Theme.clock(modelData.t - Session.start)
                    onClicked: root.go(modelData.t)
                }
            }
        }

        Btn {
            Layout.fillWidth: true
            Layout.margins: 6
            implicitHeight: 28
            visible: Session.live && Session.canRecord
            text: Session.recording ? "■  Stop recording" : "●  Record"
            tint: Theme.bad
            checked: Session.recording
            onClicked: Session.toggleRecording()
        }
    }
    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.line }
}
