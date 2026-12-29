import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import FlightDeck

ApplicationWindow {
    id: window
    property int page: 0
    readonly property var sourceNames: ({ ros: "ROS 2", mavlink: "MAVLink", demo: "Simulation" })

    width: 1440
    height: 900
    minimumWidth: 1100
    minimumHeight: 720
    visible: true
    title: "FlightDeck"
    color: "#060b11"

    Shortcut { sequence: "Space"; onActivated: Session.playing = !Session.playing }
    Shortcut { sequence: StandardKey.Open; onActivated: openDialog.open() }
    Shortcut { sequence: "Left"; onActivated: Session.cursor -= 0.1 }
    Shortcut { sequence: "Right"; onActivated: Session.cursor += 0.1 }

    FileDialog {
        id: openDialog
        title: "Open a recording"
        nameFilters: ["Recordings (*.mcap *.tlog)", "All files (*)"]
        onAccepted: Session.open(selectedFile)
    }
    FileDialog {
        id: exportDialog
        title: "Export measurements"
        fileMode: FileDialog.SaveFile
        defaultSuffix: selectedNameFilter.index === 1 ? "mat" : "csv"
        nameFilters: ["CSV (*.csv)", "MATLAB (*.mat)"]
        onAccepted: Session.exportSegment(selectedFile)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 12

        RowLayout {
            spacing: 8
            Image { source: "../packaging/flightdeck.svg"; sourceSize: Qt.size(28, 28) }
            Text { text: "FlightDeck"; color: "white"; font.pixelSize: 21; font.bold: true }
            Item { width: 10 }
            Pill { text: "Flight"; checked: window.page === 0; tint: checked ? "#38dbff" : "white"; onClicked: window.page = 0 }
            Pill { text: "Compare"; checked: window.page === 1; tint: checked ? "#38dbff" : "white"; onClicked: window.page = 1 }
            Item { Layout.fillWidth: true }
            Choice {
                implicitWidth: 130
                visible: Session.live
                model: Session.sources.map(s => window.sourceNames[s])
                currentIndex: Session.sources.indexOf(Session.source)
                onActivated: index => { Session.source = Session.sources[index] }
                Accessible.name: "Source"
            }
            Choice {
                model: Session.runs
                currentIndex: Session.run
                onActivated: index => { Session.run = index }
                Accessible.name: "Run"
                // Replacing the model resets the selection.
                onModelChanged: currentIndex = Qt.binding(() => Session.run)
            }
            Choice {
                implicitWidth: 130
                visible: Session.vehicles.length > 1
                model: Session.vehicles
                currentIndex: Session.vehicle
                onActivated: index => { Session.vehicle = index }
                Accessible.name: "Vehicle"
                onModelChanged: currentIndex = Qt.binding(() => Session.vehicle)
            }
            Pill { text: Session.loading ? "Opening…" : "Open"; enabled: !Session.loading; onClicked: openDialog.open() }
            Pill { text: "Export"; enabled: Session.vehicles.length > 0; onClicked: exportDialog.open() }
            Pill {
                visible: Session.live && Session.canRecord
                text: Session.recording ? "■ Stop recording" : "● Record"
                checked: Session.recording
                tint: "#ff6b62"
                onClicked: Session.toggleRecording()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            visible: Session.message !== ""
            implicitHeight: 38
            radius: 10
            color: "#1d2835"
            RowLayout {
                anchors { fill: parent; leftMargin: 14; rightMargin: 4 }
                Text { Layout.fillWidth: true; text: Session.message; color: "white"; font.pixelSize: 13; elide: Text.ElideMiddle }
                Pill { text: "Dismiss"; onClicked: Session.dismissMessage() }
            }
        }

        StackLayout {
            currentIndex: window.page
            FlightPage {}
            ComparePage { active: window.page === 1 }
        }
    }
}
