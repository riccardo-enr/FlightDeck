import QtQuick
import QtQuick.Layouts
import FlightDeck

ColumnLayout {
    readonly property bool exploring: Session.task === "exploration"
    spacing: 12
    RowLayout {
        spacing: 12
        Layout.fillHeight: true
        Scene { Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: exploring ? 70 : 56 }
        Signals { Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: exploring ? 30 : 44 }
    }
    Timeline { Layout.fillWidth: true }
}
