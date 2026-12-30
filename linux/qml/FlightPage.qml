import QtQuick
import QtQuick.Layouts
import FlightDeck

ColumnLayout {
    spacing: 12
    RowLayout {
        spacing: 12
        Layout.fillHeight: true
        Scene { Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 56 }
        Signals { Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 44 }
    }
    Timeline { Layout.fillWidth: true }
}
