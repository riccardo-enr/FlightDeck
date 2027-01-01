import QtQuick
import QtQuick.Controls
import FlightDeck

// `checked` marks the current choice. `quiet` drops the border, for choices in a row.
AbstractButton {
    id: root
    property color tint: Theme.text
    property bool quiet: false
    leftPadding: 9
    rightPadding: 9
    implicitHeight: 24
    opacity: enabled ? 1 : 0.4
    hoverEnabled: true
    contentItem: Text {
        text: root.text
        color: root.tint
        font.pixelSize: 12
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: 2
        color: root.checked || root.down ? Theme.selected : root.hovered || !root.quiet ? Theme.raised : "transparent"
        border.width: root.visualFocus ? 2 : root.quiet ? 0 : 1
        border.color: root.visualFocus ? Theme.text : Theme.line
    }
}
