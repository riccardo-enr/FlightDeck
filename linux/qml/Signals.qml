import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FlightDeck

Rectangle {
    id: root
    readonly property var t: Session.telemetry
    readonly property bool exploring: Session.task === "exploration"
    readonly property var suited: exploring ? [7, 8, 9, 10] : [0, 1, 4, 5, 8, 9]
    property var chosen: suited
    onSuitedChanged: chosen = suited // a project for another task replaces what was picked by hand
    // Signals this vehicle never reported would only take space from the others.
    readonly property var plots: chosen.filter(s => Session.available.includes(s))
    color: Theme.surface

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.preferredHeight: 32
            Layout.leftMargin: 8
            Layout.rightMargin: 4
            spacing: 14
            component Figure: RowLayout {
                property string label
                property string value
                property color tint: Theme.text
                spacing: 6
                Text { text: label; color: Theme.muted; font.pixelSize: 12 }
                Mono { text: value; color: tint; font.pixelSize: 14 }
            }
            Figure { visible: root.exploring; label: "Explored"; value: Theme.fixed(root.t.coverage, 1) + " %" }
            Figure { visible: root.exploring; label: "Flown"; value: Theme.fixed(root.t.flown, 1) + " m" }
            Figure { visible: !root.exploring; label: "Tracking RMSE"; value: Theme.fixed(root.t.rmse, 1) + " cm" }
            Figure { visible: !root.exploring; label: "Peak error"; value: Theme.fixed(root.t.peak, 1) + " cm" }
            Btn {
                text: "Go to peak"
                visible: !root.exploring
                enabled: !isNaN(root.t.peakTime ?? NaN)
                onClicked: { Session.playing = false; Session.cursor = root.t.peakTime }
            }
            Item { Layout.fillWidth: true }
            Btn {
                text: "Signals"
                onClicked: menu.open()
                Popup {
                    id: menu
                    y: parent.height
                    x: parent.width - width
                    padding: 1
                    background: Rectangle { color: Theme.raised; border.color: Theme.line }
                    contentItem: Column {
                        Repeater {
                            model: Session.signalNames
                            CheckBox {
                                id: box
                                required property int index
                                required property var modelData
                                readonly property bool present: Session.available.includes(index)
                                width: 236
                                height: 24
                                text: modelData.name
                                enabled: present
                                checked: root.chosen.includes(index)
                                onToggled: root.chosen = checked ? root.chosen.concat(index).sort((a, b) => a - b)
                                                                 : root.chosen.filter(s => s !== index)
                                indicator: Rectangle {
                                    x: 8; anchors.verticalCenter: parent.verticalCenter
                                    width: 14; height: 14
                                    color: box.checked && box.present ? Theme.text : "transparent"
                                    border.color: box.visualFocus ? Theme.text : Theme.muted
                                    border.width: box.checked && box.present ? 0 : 1
                                    Text { anchors.centerIn: parent; visible: box.checked && box.present; text: "✓"; color: Theme.back; font { pixelSize: 11; bold: true } }
                                }
                                contentItem: Text {
                                    leftPadding: 30
                                    text: box.text + (box.present ? "" : "  (no data)")
                                    color: box.present ? Theme.text : Theme.muted
                                    font.pixelSize: 12
                                    verticalAlignment: Text.AlignVCenter
                                }
                                background: Rectangle { color: box.hovered ? Theme.selected : "transparent" }
                            }
                        }
                    }
                }
            }
        }
        // Anchors, because a RowLayout does not always make room when the button appears.
        Item {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 4
            implicitHeight: 24
            Text {
                anchors { left: parent.left; right: clear.visible ? clear.left : parent.right; verticalCenter: parent.verticalCenter }
                color: Theme.muted
                font.pixelSize: 12
                elide: Text.ElideRight
                text: Session.hasSegment
                      ? "Measured over the " + (Session.segmentEnd - Session.segmentStart).toFixed(1) + " s you selected"
                      : root.exploring ? "Drag across a plot to select a part to export."
                      : "Measured over the time shown. Drag across a plot to select a part."
            }
            Btn {
                id: clear
                anchors.right: parent.right
                visible: Session.hasSegment
                implicitHeight: 20
                text: "Clear selection"
                onClicked: Session.setSegment(0, 0)
            }
        }

        Repeater {
            model: root.plots
            ColumnLayout {
                id: plot
                required property int index
                required property int modelData
                readonly property bool last: index === root.plots.length - 1
                readonly property var info: Session.signalNames[modelData]
                property real shown: Session.valueAt(modelData)
                property real truth: Session.trueValueAt(modelData)
                function refresh() { shown = Session.valueAt(modelData); truth = Session.trueValueAt(modelData) }
                spacing: 0
                Layout.preferredHeight: last ? 118 : 100 // the last one also holds the time axis
                Connections {
                    target: Session
                    function onFrameChanged() { plot.refresh() }
                    function onHoverChanged() { plot.refresh() }
                }
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
                RowLayout {
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                    Layout.preferredHeight: 18
                    Text { text: plot.info.name; color: Theme.text; font.pixelSize: 12; Layout.fillWidth: true }
                    Mono { visible: !isNaN(plot.truth); text: "true " + Theme.fixed(plot.truth, 1) + " " + plot.info.unit; color: Theme.warm; Layout.rightMargin: 12 }
                    Mono { text: Theme.fixed(plot.shown, 1) + " " + plot.info.unit; color: isNaN(Session.hover) ? Theme.text : Theme.muted }
                }
                PlotItem {
                    id: item
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    signalIndex: plot.modelData
                    timeAxis: plot.last
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.CrossCursor
                        property real from
                        property bool dragging: false
                        preventStealing: true
                        onPressed: mouse => { from = mouse.x; dragging = false; Session.playing = false }
                        onPositionChanged: mouse => {
                            Session.hover = item.timeAt(mouse.x)
                            if (!pressed) return
                            if (Math.abs(mouse.x - from) > 5) dragging = true
                            if (dragging) Session.setSegment(item.timeAt(from), item.timeAt(mouse.x))
                        }
                        onReleased: mouse => { if (!dragging) Session.cursor = item.timeAt(mouse.x) }
                        onExited: Session.hover = NaN
                    }
                }
            }
        }
        Text {
            visible: root.plots.length === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            text: "Choose a signal to plot"
            color: Theme.muted
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }
}
