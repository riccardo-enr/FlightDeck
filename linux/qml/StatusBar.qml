import QtQuick
import QtQuick.Layouts
import FlightDeck

RowLayout {
    id: root
    property int page: 0
    signal pageRequested(int index)
    signal exportRequested()
    readonly property var t: Session.telemetry
    spacing: 22

    component Status: Row {
        property string label
        property string value
        property bool good: true
        visible: value !== ""
        spacing: 7
        Text { text: label; color: Theme.muted; font.pixelSize: 13 }
        Text { text: value; color: good ? Theme.text : Theme.warm; font { pixelSize: 13; weight: Font.DemiBold } }
    }

    Rectangle {
        implicitWidth: views.implicitWidth + 6
        implicitHeight: 36
        radius: 9
        color: Theme.surface
        Row {
            id: views
            anchors.centerIn: parent
            spacing: 2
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
