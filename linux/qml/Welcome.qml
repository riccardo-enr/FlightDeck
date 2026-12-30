import QtQuick
import QtQuick.Layouts
import FlightDeck

Item {
    id: root
    signal openRequested()

    ColumnLayout {
        anchors.centerIn: parent
        width: 520
        spacing: 14
        Text {
            text: Session.source === "mavlink" ? "Listening for MAVLink" : "Listening for ROS 2"
            color: Theme.text
            font { pixelSize: 28; bold: true }
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            lineHeight: 1.35
            color: Theme.muted
            font.pixelSize: 15
            text: Session.source === "mavlink"
                  ? "The flight appears here as soon as an autopilot sends to UDP port " + Session.mavlinkPort + " on this computer. FlightDeck never sends anything back."
                  : "The flight appears here as soon as PX4 topics are published. If nothing shows up, check that ROS_DOMAIN_ID matches and that the uXRCE-DDS agent is running."
        }
        RowLayout {
            Layout.topMargin: 8
            spacing: 10
            Btn { text: "Open a recording"; primary: true; implicitHeight: 38; leftPadding: 18; rightPadding: 18; onClicked: root.openRequested() }
            Btn { text: "Try the simulation"; implicitHeight: 38; leftPadding: 18; rightPadding: 18; onClicked: Session.source = "demo" }
        }
        Text { text: "Opens MCAP, PX4 .ulg and MAVLink .tlog files."; color: Theme.muted; font.pixelSize: 13 }
    }
}
