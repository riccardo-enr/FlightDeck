import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FlightDeck

ColumnLayout {
    id: root
    spacing: 12
    readonly property var t: Session.telemetry
    property var plots: [0, 1, 4, 5, 8, 9]

    function fixed(value, digits) { return value === undefined || isNaN(value) ? "—" : value.toFixed(digits) }

    component Stat: ColumnLayout {
        property string label
        property string value
        property string unit
        property color tint: "white"
        spacing: 2
        Mono { text: label; color: "#91a6ba"; font.pixelSize: 11 }
        Mono { text: value + (value === "—" ? "" : unit); color: tint; font.pixelSize: 18 }
    }
    component Health: RowLayout {
        property string label
        property string value
        property bool good: true
        Text { text: label; color: "#91a6ba"; font.pixelSize: 13; Layout.fillWidth: true }
        Mono { text: value; color: value === "—" ? "#91a6ba" : good ? "#4fe8ab" : "#ffab30" }
    }

    RowLayout {
        spacing: 12
        Layout.fillHeight: true

        ColumnLayout {
            spacing: 12
            Layout.preferredWidth: 58
            Layout.fillWidth: true
            Scene { Layout.fillWidth: true; Layout.fillHeight: true }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 206
                radius: 16
                color: "#111821"
                RowLayout {
                    anchors { fill: parent; margins: 12; rightMargin: 20 }
                    spacing: 24
                    HorizonItem {
                        Layout.preferredWidth: 182
                        Layout.preferredHeight: 182
                        roll: root.t.roll ?? 0
                        pitch: root.t.pitch ?? 0
                        opacity: root.t.roll === undefined ? 0.3 : 1
                    }
                    GridLayout {
                        columns: 3
                        columnSpacing: 26
                        rowSpacing: 12
                        Stat { label: "ALTITUDE"; value: root.fixed(root.t.altitude, 2); unit: " m"; Layout.preferredWidth: 92 }
                        Stat { label: "SPEED"; value: root.fixed(root.t.speed, 2); unit: " m/s"; Layout.preferredWidth: 104 }
                        Stat { label: "HEADING"; value: root.fixed(Math.round(root.t.heading) % 360, 0); unit: "°"; Layout.preferredWidth: 70 }
                        Stat { label: "ROLL"; value: root.fixed(root.t.roll, 1); unit: "°" }
                        Stat { label: "PITCH"; value: root.fixed(root.t.pitch, 1); unit: "°" }
                        Stat { label: "BATTERY"; value: root.fixed(root.t.battery, 0); unit: "%"; tint: root.t.battery < 25 ? "#ffab30" : "white" }
                        Stat { label: "RMSE"; value: root.fixed(root.t.rmse, 1); unit: " cm"; tint: "#38dbff" }
                        Stat { label: "PEAK"; value: root.fixed(root.t.peak, 1); unit: " cm"; tint: "#ffab30" }
                        Pill {
                            text: "Go to peak"
                            enabled: !isNaN(root.t.peakTime ?? NaN)
                            onClicked: Session.cursor = root.t.peakTime
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 9
                        Health { label: "Telemetry"; good: root.t.connected; value: root.t.connected ? "Receiving" : "No data" }
                        Health { label: "Mode"; good: root.t.armed ?? false; value: root.t.mode ? root.t.mode + (root.t.armed ? " · armed" : " · disarmed") : "—" }
                        Health { label: "GPS"; good: root.t.gpsOk ?? true; value: root.t.gps ?? "—" }
                        Health { label: "Estimator"; good: root.t.estimator ?? true; value: root.t.estimator === undefined ? "—" : root.t.estimator ? "Healthy" : "Check" }
                        Health { label: "Link"; value: root.t.link ?? "—" }
                    }
                }
            }
        }

        Rectangle {
            Layout.preferredWidth: 42
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 16
            color: "#111821"
            ColumnLayout {
                anchors { fill: parent; margins: 14 }
                spacing: 6
                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater {
                        model: Session.signalNames
                        Pill {
                            required property int index
                            required property var modelData
                            implicitHeight: 26
                            leftPadding: 9; rightPadding: 9
                            text: modelData.name
                            checked: root.plots.includes(index)
                            tint: checked ? "#38dbff" : "#91a6ba"
                            onClicked: root.plots = checked ? root.plots.filter(p => p !== index)
                                                            : root.plots.concat(index).sort((a, b) => a - b)
                        }
                    }
                }
                RowLayout {
                    Text {
                        Layout.fillWidth: true
                        text: Session.hasSegment
                              ? "Segment: " + (Session.segmentEnd - Session.segmentStart).toFixed(1) + " s. RMSE, export and comparison use it."
                              : "Click to move the cursor. Drag to select a segment."
                        color: "#91a6ba"
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                    Pill { visible: Session.hasSegment; implicitHeight: 24; text: "Clear"; onClicked: Session.setSegment(0, 0) }
                }
                Repeater {
                    model: root.plots
                    ColumnLayout {
                        id: plot
                        required property int modelData
                        readonly property var info: Session.signalNames[modelData]
                        spacing: 0
                        RowLayout {
                            Text { text: plot.info.name; color: "white"; font.pixelSize: 12; Layout.fillWidth: true }
                            Mono {
                                text: root.fixed(root.t.values ? root.t.values[plot.modelData] : undefined, 1) + " " + plot.info.unit
                                color: "#38dbff"
                            }
                        }
                        PlotItem {
                            id: item
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            signalIndex: plot.modelData
                            MouseArea {
                                anchors.fill: parent
                                property real from
                                property bool dragging: false
                                preventStealing: true
                                onPressed: mouse => { from = mouse.x; dragging = false; Session.playing = false }
                                onPositionChanged: mouse => {
                                    if (Math.abs(mouse.x - from) > 5) dragging = true
                                    if (dragging) Session.setSegment(item.timeAt(from), item.timeAt(mouse.x))
                                }
                                onReleased: mouse => { if (!dragging) Session.cursor = item.timeAt(mouse.x) }
                            }
                        }
                    }
                }
                Item { visible: root.plots.length === 0; Layout.fillHeight: true }
            }
        }
    }
    Transport { Layout.fillWidth: true }
}
