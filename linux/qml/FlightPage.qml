import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FlightDeck

ColumnLayout {
    readonly property bool exploring: Session.task === "exploration"
    spacing: 0
    SplitView {
        id: split
        Layout.fillWidth: true
        Layout.fillHeight: true
        handle: Rectangle { implicitWidth: 5; color: SplitHandle.hovered || SplitHandle.pressed ? Theme.muted : Theme.line }
        Scene { SplitView.fillWidth: true; SplitView.minimumWidth: 320 }
        Signals { SplitView.preferredWidth: split.width * (exploring ? 0.32 : 0.48); SplitView.minimumWidth: 380 }
    }
    Timeline { Layout.fillWidth: true }
}
