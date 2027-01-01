import QtQuick
import QtQuick.Layouts
import FlightDeck

Rectangle {
    id: root
    property int page: 0
    signal pageRequested(int index)
    signal exportRequested()
    readonly property var t: Session.telemetry
    implicitHeight: 34
    color: Theme.back

    component Status: Row {
        property string label
        property string value
        property bool good: true
        visible: value !== ""
        spacing: 6
        Rectangle { width: 1; height: 16; color: Theme.line }
        Text { leftPadding: 4; text: label; color: Theme.muted; font.pixelSize: 12 }
        Text { text: value; color: good ? Theme.text : Theme.warm; font.pixelSize: 12 }
    }

    RowLayout {
        anchors { fill: parent; leftMargin: 6; rightMargin: 6 }
        spacing: 10
        Row {
            spacing: 1
            Repeater {
                model: ["Flight", "Compare"]
                Btn {
                    required property int index
                    required property string modelData
                    text: modelData
                    quiet: true
                    checked: root.page === index
                    tint: checked ? Theme.text : Theme.muted
                    onClicked: root.pageRequested(index)
                }
            }
        }
        Status {
            visible: Session.vehicles.length > 0 && !root.t.connected
            label: "Telemetry"; value: "No data"; good: false
        }
        Status { label: "Mode"; value: root.t.mode ? root.t.mode + (root.t.armed ? "" : ", disarmed") : ""; good: root.t.armed ?? true }
        Status { label: "Battery"; value: root.t.battery === undefined ? "" : root.t.battery.toFixed(0) + "%"; good: !(root.t.battery < 25) }
        Status { label: "GPS"; value: root.t.gps ?? ""; good: root.t.gpsOk ?? true }
        Status { label: "Estimator"; value: root.t.estimator === undefined ? "" : root.t.estimator ? "Healthy" : "Check"; good: root.t.estimator ?? true }
        Status { label: "Link"; value: root.t.link ?? "" }
        Item { Layout.fillWidth: true }
        Btn {
            text: Session.hasSegment ? "Export selection" : "Export CSV"
            enabled: Session.vehicles.length > 0
            onClicked: root.exportRequested()
        }
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
}
