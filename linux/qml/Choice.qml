import QtQuick
import QtQuick.Controls
import FlightDeck

ComboBox {
    id: root
    implicitHeight: 32
    implicitWidth: 220
    leftPadding: 11
    font.pixelSize: 13
    contentItem: Text {
        text: root.displayText
        color: Theme.text
        font: root.font
        elide: Text.ElideMiddle
        rightPadding: 16
        verticalAlignment: Text.AlignVCenter
    }
    indicator: Text {
        x: root.width - width - 11
        anchors.verticalCenter: parent.verticalCenter
        text: "▾"
        color: Theme.muted
        visible: root.enabled
    }
    background: Rectangle {
        radius: 7
        color: root.hovered ? "#232a33" : Theme.raised
        border.width: root.visualFocus ? 2 : 0
        border.color: Theme.accent
    }
    delegate: ItemDelegate {
        id: option
        required property int index
        required property string modelData
        width: ListView.view.width
        highlighted: root.highlightedIndex === index
        contentItem: Text { text: option.modelData; color: Theme.text; font: root.font; elide: Text.ElideMiddle }
        background: Rectangle { radius: 5; color: option.highlighted ? "#2a323c" : "transparent" }
    }
    popup: Popup {
        y: root.height + 4
        width: root.width
        padding: 4
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 320)
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: root.popup.visible ? root.delegateModel : null
        }
        background: Rectangle { radius: 9; color: Theme.raised; border.color: Theme.line }
    }
}
