import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FlightDeck

ColumnLayout {
    id: root
    property bool active: false
    signal openRequested()
    readonly property var result: Session.comparison
    readonly property bool ready: result.a !== undefined
    // Name, unit, and whether a lower value is better.
    readonly property var rows: [
        ["Tracking RMSE", "cm", true], ["Horizontal RMSE", "cm", true], ["Vertical RMSE", "cm", true], ["Peak error", "cm", true],
        ["Mean solver time", "ms", true], ["Peak solver time", "ms", true], ["Controller frequency", "Hz", false]]
    spacing: 14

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
        const a = result.a[0], b = result.b[0]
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
        implicitWidth: 26; implicitHeight: 26; radius: 6
        color: tint
        Text { id: letter; anchors.centerIn: parent; color: Theme.back; font { pixelSize: 14; bold: true } }
    }

    // Rows, because a RowLayout does not make room when a vehicle selector appears.
    Item {
        Layout.fillWidth: true
        implicitHeight: 32
        Row {
            spacing: 24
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
            anchors.right: parent.right
            spacing: 8
            Btn { text: "Open…"; onClicked: root.openRequested() }
            Btn { text: "Compare again"; visible: Session.live; onClicked: root.run() }
        }
    }

    ColumnLayout {
        spacing: 5
        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: root.result.error ? Theme.warm : Theme.text
            font { pixelSize: 22; bold: true }
            text: root.ready ? root.headline() : root.result.error ? root.result.error : "Open a second run to compare"
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.muted
            font.pixelSize: 13
            text: root.ready ? root.result.duration.toFixed(1) + " s of the same reference, from " + Theme.clock(root.result.startA)
                    + " in A and " + Theme.clock(root.result.startB) + " in B. The references differ by " + root.result.residual.toFixed(1) + " cm on average."
                : "FlightDeck takes the part of run A selected on the Flight page, or the part shown there, and finds where run B follows the same reference."
        }
    }

    RowLayout {
        visible: root.ready
        spacing: 12
        Layout.fillHeight: true
        Rectangle {
            Layout.preferredWidth: 470
            Layout.fillHeight: true
            radius: 12
            color: Theme.surface
            ColumnLayout {
                anchors { fill: parent; margins: 16 }
                spacing: 0
                RowLayout {
                    Item { Layout.fillWidth: true }
                    Repeater {
                        model: [["A", Theme.accent], ["B", Theme.second], ["B − A", Theme.muted]]
                        Mono { required property var modelData; text: modelData[0]; color: modelData[1]; font.pixelSize: 13; Layout.preferredWidth: 92; horizontalAlignment: Text.AlignRight }
                    }
                }
                Repeater {
                    model: root.ready ? root.rows : []
                    ColumnLayout {
                        id: row
                        required property int index
                        required property var modelData
                        readonly property real a: root.result.a ? root.result.a[index] : NaN
                        readonly property real b: root.result.b ? root.result.b[index] : NaN
                        readonly property real change: b - a
                        readonly property bool same: isNaN(change) || Math.abs(change) < 0.05
                        spacing: 0
                        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line; Layout.topMargin: 9; Layout.bottomMargin: 9 }
                        RowLayout {
                            Text { text: row.modelData[0]; color: Theme.text; font.pixelSize: 13; Layout.fillWidth: true }
                            Mono { text: Theme.fixed(row.a, 1); font.pixelSize: 14; Layout.preferredWidth: 92; horizontalAlignment: Text.AlignRight }
                            Mono { text: Theme.fixed(row.b, 1); font.pixelSize: 14; Layout.preferredWidth: 92; horizontalAlignment: Text.AlignRight }
                            Mono {
                                text: isNaN(row.change) ? "–" : (row.same ? "0.0" : (row.change > 0 ? "+" : "") + row.change.toFixed(1)) + " " + row.modelData[1]
                                color: row.same ? Theme.muted : (row.change < 0) === row.modelData[2] ? Theme.good : Theme.bad
                                font.pixelSize: 14
                                Layout.preferredWidth: 92
                                horizontalAlignment: Text.AlignRight
                            }
                        }
                    }
                }
                Item { Layout.fillHeight: true }
                Text { text: "Green means B is better."; color: Theme.muted; font.pixelSize: 12 }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 12
            color: Theme.surface
            ColumnLayout {
                anchors { fill: parent; margins: 16 }
                Text { text: "Tracking error over the matched part, cm"; color: Theme.text; font.pixelSize: 13 }
                PlotItem { signalIndex: -1; Layout.fillWidth: true; Layout.fillHeight: true }
            }
        }
    }
    Item { visible: !root.ready; Layout.fillHeight: true }
}
