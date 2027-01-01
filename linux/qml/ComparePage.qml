import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FlightDeck

ColumnLayout {
    id: root
    property bool active: false
    signal openRequested()
    readonly property var result: Session.comparison
    readonly property bool ready: result.measures !== undefined
    spacing: 0

    function run() {
        if (runA.currentIndex >= 0 && runB.currentIndex >= 0)
            Session.compare(runA.currentIndex, vehicleA.currentIndex, runB.currentIndex, vehicleB.currentIndex)
    }
    function reset() {
        runA.currentIndex = Session.run
        vehicleA.currentIndex = Session.vehicle
        runB.currentIndex = Session.runs.length < 2 ? -1 : Session.run === Session.runs.length - 1 ? Session.run - 1 : Session.runs.length - 1
        run()
    }
    function choose(a, vehicleOfA, b, vehicleOfB) {
        runA.currentIndex = a
        vehicleA.currentIndex = vehicleOfA
        runB.currentIndex = b
        vehicleB.currentIndex = vehicleOfB
        run()
    }
    function headline() {
        const { a, b } = result.measures.find(m => m.key === "rmse_cm")
        if (isNaN(a) || isNaN(b)) return "Matched, but there is no tracking error to compare"
        if (Math.abs(a - b) < 0.05) return "Both runs track equally well"
        const better = a < b ? "A" : "B"
        return better + " tracks better: " + Math.min(a, b).toFixed(1) + " cm RMSE against " + Math.max(a, b).toFixed(1) + " cm"
    }
    onActiveChanged: if (active) reset()

    component VehicleChoice: Choice {
        property int run: -1
        implicitWidth: 130
        visible: count > 1
        model: Session.runs.length && Session.vehicles.length >= 0 ? Session.vehiclesOf(run) : []
        onActivated: root.run()
    }
    component Tag: Rectangle {
        property alias text: letter.text
        property color tint
        implicitWidth: 18; implicitHeight: 18
        color: tint
        Text { id: letter; anchors.centerIn: parent; color: Theme.back; font { pixelSize: 12; bold: true } }
    }

    // Rows, because a RowLayout does not make room when a vehicle selector appears.
    Item {
        Layout.fillWidth: true
        Layout.margins: 4
        Layout.leftMargin: 8
        implicitHeight: 26
        Row {
            spacing: 16
            Row {
                spacing: 8
                Tag { text: "A"; tint: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                Choice { id: runA; model: Session.runs; Accessible.name: "Run A"; onActivated: root.run() }
                VehicleChoice { id: vehicleA; run: runA.currentIndex; Accessible.name: "Vehicle A" }
            }
            Row {
                spacing: 8
                Tag { text: "B"; tint: Theme.second; anchors.verticalCenter: parent.verticalCenter }
                Choice { id: runB; model: Session.runs; Accessible.name: "Run B"; onActivated: root.run() }
                VehicleChoice { id: vehicleB; run: runB.currentIndex; Accessible.name: "Vehicle B" }
            }
        }
        Row {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            spacing: 4
            Btn { text: "Open…"; onClicked: root.openRequested() }
            Btn { text: "Compare again"; visible: Session.live; onClicked: root.run() }
        }
    }

    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
    ColumnLayout {
        spacing: 2
        Layout.margins: 8
        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: root.result.error ? Theme.warm : Theme.text
            font { pixelSize: 13; weight: Font.DemiBold }
            text: root.ready ? root.headline() : root.result.error ? root.result.error : "Open a second run to compare"
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.muted
            font.pixelSize: 12
            text: root.ready ? root.result.duration.toFixed(1) + " s of the same reference, from " + Theme.clock(root.result.startA)
                    + " in A and " + Theme.clock(root.result.startB) + " in B. The references differ by " + root.result.referenceDifference.toFixed(1) + " cm on average."
                : "FlightDeck takes the part of run A selected on the Flight page, or the part shown there, and finds where run B follows the same reference."
        }
    }

    Rectangle { visible: root.ready; Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
    RowLayout {
        visible: root.ready
        spacing: 0
        Layout.fillHeight: true
        Rectangle {
            Layout.preferredWidth: 420
            Layout.fillHeight: true
            color: Theme.surface
            ColumnLayout {
                anchors { left: parent.left; right: parent.right; top: parent.top }
                spacing: 0
                component Cell: Mono { font.pixelSize: 12; Layout.preferredWidth: 84; horizontalAlignment: Text.AlignRight }
                RowLayout {
                    Layout.preferredHeight: 24
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                    Text { text: "Measure"; color: Theme.muted; font.pixelSize: 12; Layout.fillWidth: true }
                    Cell { text: "A"; color: Theme.accent }
                    Cell { text: "B"; color: Theme.second }
                    Cell { text: "B − A"; color: Theme.muted }
                }
                Repeater {
                    model: root.ready ? root.result.measures : []
                    ColumnLayout {
                        id: row
                        required property var modelData
                        readonly property real a: modelData.a
                        readonly property real b: modelData.b
                        readonly property real change: b - a
                        readonly property bool same: isNaN(change) || Math.abs(change) < 0.05
                        spacing: 0
                        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
                        RowLayout {
                            Layout.preferredHeight: 24
                            Layout.leftMargin: 8
                            Layout.rightMargin: 8
                            Text { text: row.modelData.name + ", " + row.modelData.unit; color: Theme.text; font.pixelSize: 12; Layout.fillWidth: true }
                            Cell { text: Theme.fixed(row.a, 1) }
                            Cell { text: Theme.fixed(row.b, 1) }
                            Cell {
                                text: isNaN(row.change) ? "–" : row.same ? "0.0" : (row.change > 0 ? "+" : "") + row.change.toFixed(1)
                                color: row.same || !row.modelData.better ? Theme.muted : row.change * row.modelData.better > 0 ? Theme.good : Theme.bad
                            }
                        }
                    }
                }
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
                Text { Layout.margins: 8; text: "Green means B is better, red that it is worse."; color: Theme.muted; font.pixelSize: 12 }
            }
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Theme.line }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Theme.surface
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                Text { Layout.leftMargin: 8; Layout.preferredHeight: 24; verticalAlignment: Text.AlignVCenter; text: "Tracking error over the matched part, cm"; color: Theme.text; font.pixelSize: 12 }
                PlotItem { signalIndex: -1; Layout.fillWidth: true; Layout.fillHeight: true }
            }
        }
    }
    Item { visible: !root.ready; Layout.fillHeight: true }
}
