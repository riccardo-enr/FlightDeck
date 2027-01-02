import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import FlightDeck

ApplicationWindow {
    id: window
    property int page: 0

    // For Remote.
    function compare(runA, vehicleA, runB, vehicleB) {
        page = 1
        comparePage.choose(runA, vehicleA, runB, vehicleB)
    }

    width: 1440
    height: 900
    minimumWidth: 1120
    minimumHeight: 720
    visible: true
    title: Session.project ? Session.project + " – FlightDeck" : "FlightDeck"
    color: Theme.back

    Shortcut { sequence: "Space"; onActivated: Session.playing = !Session.playing }
    Shortcut { sequence: "Left"; onActivated: Session.cursor -= 0.1 }
    Shortcut { sequence: "Right"; onActivated: Session.cursor += 0.1 }
    Shortcut { sequence: "Escape"; onActivated: Session.setSegment(0, 0) }
    Shortcut { sequence: StandardKey.Open; onActivated: openDialog.open() }
    Shortcut { sequence: "Ctrl+E"; enabled: Session.vehicles.length > 0; onActivated: exportDialog.open() }
    Shortcut { sequence: "N"; onActivated: sidebar.step(1) }
    Shortcut { sequence: "P"; onActivated: sidebar.step(-1) }

    function openAll(files) {
        Session.dismissMessage()
        files.forEach(file => Session.open(file))
    }

    FileDialog {
        id: openDialog
        title: "Open recordings"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Recordings (*.mcap *.ulg *.tlog)", "All files (*)"]
        onAccepted: window.openAll(selectedFiles)
    }
    FileDialog {
        id: exportDialog
        title: "Export measurements"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "csv"
        nameFilters: ["CSV (*.csv)"]
        onAccepted: Session.exportSegment(selectedFile)
    }

    // A line of text above the page, with its buttons as children.
    component Notice: Rectangle {
        property alias text: label.text
        default property alias buttons: row.data
        Layout.fillWidth: true
        visible: text !== ""
        implicitHeight: Math.max(30, label.implicitHeight + 12)
        color: Theme.raised
        RowLayout {
            id: row
            anchors { fill: parent; leftMargin: 10; rightMargin: 3 }
            Text {
                id: label
                Layout.fillWidth: true
                textFormat: Text.PlainText
                color: Theme.text
                font.pixelSize: 13
                wrapMode: Text.Wrap
                maximumLineCount: 8
                elide: Text.ElideRight
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            id: sidebar
            Layout.fillHeight: true
            Layout.preferredWidth: 224
            onOpenRequested: openDialog.open()
            onMomentChosen: window.page = 0
        }
        ColumnLayout {
            spacing: 0

            StatusBar {
                Layout.fillWidth: true
                page: window.page
                onPageRequested: index => { window.page = index }
                onExportRequested: exportDialog.open()
            }
            Notice {
                text: Updater.text
                Btn {
                    visible: Updater.offered
                    enabled: !Session.recording  // the build would compete with it for the CPU
                    text: "Update"
                    onClicked: Updater.install()
                }
                Btn {
                    visible: !Updater.running
                    text: Updater.offered ? "Not now" : "Dismiss"
                    quiet: true
                    onClicked: Updater.dismiss()
                }
            }
            Notice {
                text: Session.message
                Btn { text: "Dismiss"; quiet: true; onClicked: Session.dismissMessage() }
            }
            StackLayout {
                currentIndex: window.page === 1 ? 2 : Session.vehicles.length ? 1 : 0
                Item { Welcome { anchors { fill: parent; margins: 14 } onOpenRequested: openDialog.open() } }
                FlightPage {}
                Item {
                    ComparePage {
                        id: comparePage
                        anchors.fill: parent
                        active: window.page === 1
                        onOpenRequested: openDialog.open()
                    }
                }
            }
        }
    }

    DropArea {
        id: drop
        anchors.fill: parent
        keys: ["text/uri-list"]
        onDropped: event => window.openAll(event.urls)
        Rectangle {
            anchors.fill: parent
            visible: drop.containsDrag
            color: "#d0161616"
            border { width: 2; color: Theme.text }
            Text { anchors.centerIn: parent; text: "Drop to open"; color: Theme.text; font { pixelSize: 26; bold: true } }
        }
    }
}
