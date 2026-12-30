import QtQuick
import QtQuick.Controls
import FlightDeck

// `checked` marks the current choice. `primary` marks the one main action.
AbstractButton {
    id: root
    property color tint: Theme.text
    property bool primary: false
    property bool quiet: false
    leftPadding: 11
    rightPadding: 11
    implicitHeight: 30
    opacity: enabled ? 1 : 0.4
    hoverEnabled: true
    contentItem: Text {
        text: root.text
        color: root.primary ? Theme.back : root.tint
        font.pixelSize: 13
        font.weight: root.primary || root.checked ? Font.DemiBold : Font.Normal
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: 7
        color: root.primary ? (root.hovered ? Qt.lighter(Theme.accent, 1.12) : Theme.accent)
             : root.checked ? "#2a323c" : root.hovered || root.down ? "#232a33" : root.quiet ? "transparent" : Theme.raised
        border.width: root.visualFocus ? 2 : 0
        border.color: Theme.accent
    }
}
