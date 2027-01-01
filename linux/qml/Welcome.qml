import QtQuick
import QtQuick.Layouts
import FlightDeck

Item {
    id: root
    signal openRequested()

    ColumnLayout {
        anchors.centerIn: parent
        width: 440
        spacing: 8
        Text {
            text: Session.source === "mavlink" ? "Listening for MAVLink" : "Listening for ROS 2"
            color: Theme.text
            font { pixelSize: 14; weight: Font.DemiBold }
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.muted
            font.pixelSize: 12
            text: Session.source === "mavlink"
                  ? "The flight appears here as soon as an autopilot sends to UDP port " + Session.mavlinkPort + " on this computer. FlightDeck never sends anything back."
                  : "The flight appears here as soon as PX4 topics are published. If nothing shows up, check that ROS_DOMAIN_ID matches and that the uXRCE-DDS agent is running."
        }
        RowLayout {
            Layout.topMargin: 4
            spacing: 6
            Btn { text: "Open a recording"; onClicked: root.openRequested() }
            Btn { text: "Try the simulation"; onClicked: Session.source = "demo" }
        }
        Text { text: "Opens MCAP, PX4 .ulg and MAVLink .tlog files."; color: Theme.muted; font.pixelSize: 12 }
    }
}
