import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FlightDeck

ColumnLayout {
    id: root
    property bool active: false
    readonly property var result: Session.comparison
    readonly property bool ready: result.a !== undefined
    readonly property var rows: [
        ["Tracking RMSE", "cm"], ["Horizontal RMSE", "cm"], ["Vertical RMSE", "cm"], ["Peak error", "cm"],
        ["Mean solver time", "ms"], ["Peak solver time", "ms"], ["Controller frequency", "Hz"]]
    spacing: 12

    function run() { Session.compare(runA.currentIndex, vehicleA.currentIndex, runB.currentIndex, vehicleB.currentIndex) }
    function fixed(v) { return v === undefined || isNaN(v) ? "—" : v.toFixed(1) }
    function reset() {
        runA.currentIndex = Session.run
        runB.currentIndex = Session.runs.length < 2 ? -1 : Session.run === 0 ? Session.runs.length - 1 : Session.run - 1
        if (Session.runs.length > 1) run()
    }
    onActiveChanged: if (active) reset()

    component VehicleChoice: Choice {
        property int run: -1
        enabled: count > 1
        implicitWidth: 130
        model: Session.runs.length && Session.vehicles.length >= 0 ? Session.vehiclesOf(run) : []
    }

    RowLayout {
        spacing: 8
        Mono { text: "A"; color: "#38dbff"; font.pixelSize: 16 }
        Choice { id: runA; model: Session.runs; implicitWidth: 240; Accessible.name: "Run A" }
        VehicleChoice { id: vehicleA; run: runA.currentIndex; Accessible.name: "Vehicle A" }
        Item { width: 12 }
        Mono { text: "B"; color: "#ffab30"; font.pixelSize: 16 }
        Choice { id: runB; model: Session.runs; implicitWidth: 240; Accessible.name: "Run B" }
        VehicleChoice { id: vehicleB; run: runB.currentIndex; Accessible.name: "Vehicle B" }
        Item { width: 12 }
        Pill { text: "Compare"; tint: "#38dbff"; checked: true; enabled: runB.currentIndex >= 0; onClicked: root.run() }
        Item { Layout.fillWidth: true }
    }

    Text {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: root.result.error ? "#ffab30" : "#91a6ba"
        font.pixelSize: 14
        text: root.result.error ? root.result.error
            : root.ready ? root.result.duration.toFixed(1) + " s of the same reference, from " + root.result.startA.toFixed(1)
                + " s in A and " + root.result.startB.toFixed(1) + " s in B. The two references differ by "
                + root.result.residual.toFixed(1) + " cm on average."
            : Session.runs.length < 2 ? "Open a recording to compare it with this run."
            : "FlightDeck finds where run B follows the segment selected in run A."
    }

    Rectangle {
        visible: root.ready
        Layout.fillWidth: true
        implicitHeight: table.implicitHeight + 32
        radius: 16
        color: "#111821"
        ColumnLayout {
            id: table
            anchors { fill: parent; margins: 16 }
            spacing: 10
            RowLayout {
                Text { text: "Metric"; color: "#91a6ba"; font.pixelSize: 13; Layout.fillWidth: true }
                Repeater {
                    model: [["A", "#38dbff"], ["B", "#ffab30"], ["B − A", "#91a6ba"]]
                    Mono { required property var modelData; text: modelData[0]; color: modelData[1]; Layout.preferredWidth: 130; horizontalAlignment: Text.AlignRight }
                }
            }
            Repeater {
                model: root.ready ? root.rows : []
                RowLayout {
                    id: row
                    required property int index
                    required property var modelData
                    readonly property real a: root.result.a ? root.result.a[index] : NaN
                    readonly property real b: root.result.b ? root.result.b[index] : NaN
                    Text { text: row.modelData[0]; color: "white"; font.pixelSize: 15; Layout.fillWidth: true }
                    Repeater {
                        model: [root.fixed(row.a), root.fixed(row.b), (row.b - row.a > 0 ? "+" : "") + root.fixed(row.b - row.a)]
                        Mono {
                            required property string modelData
                            text: modelData === "—" ? modelData : modelData + " " + row.modelData[1]
                            font.pixelSize: 15
                            Layout.preferredWidth: 130
                            horizontalAlignment: Text.AlignRight
                        }
                    }
                }
            }
        }
    }
    Rectangle {
        visible: root.ready
        Layout.fillWidth: true
        Layout.fillHeight: true
        radius: 16
        color: "#111821"
        ColumnLayout {
            anchors { fill: parent; margins: 16 }
            Text { text: "Tracking error over the segment, cm"; color: "white"; font.pixelSize: 14 }
            PlotItem { signalIndex: -1; Layout.fillWidth: true; Layout.fillHeight: true }
        }
    }
    Item { visible: !root.ready; Layout.fillHeight: true }
}
