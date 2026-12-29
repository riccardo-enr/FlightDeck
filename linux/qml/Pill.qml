import QtQuick
import QtQuick.Controls

// The app's one button style. `tint` colours the label and, when checked, the fill.
AbstractButton {
    id: root
    property color tint: "white"
    padding: 0
    leftPadding: 12
    rightPadding: 12
    implicitHeight: 32
    opacity: enabled ? 1 : 0.4
    hoverEnabled: true
    contentItem: Text {
        text: root.text
        color: root.tint
        font.pixelSize: 13
        font.weight: Font.Medium
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: height / 2
        color: root.checked ? Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.18)
                            : root.hovered || root.down ? "#1d2835" : "#111821"
        border.width: root.visualFocus ? 2 : 0
        border.color: "#38dbff"
    }
}
