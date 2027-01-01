import QtQuick
import QtQuick.Controls
import FlightDeck

ComboBox {
    id: root
    implicitHeight: 26
    implicitWidth: 220
    leftPadding: 8
    font.pixelSize: 12
    contentItem: Text {
        text: root.displayText
        color: Theme.text
        font: root.font
        elide: Text.ElideMiddle
        rightPadding: 16
        verticalAlignment: Text.AlignVCenter
    }
    indicator: Text {
        x: root.width - width - 8
        anchors.verticalCenter: parent.verticalCenter
        text: "▾"
        color: Theme.muted
        visible: root.enabled
    }
    background: Rectangle {
        radius: 2
        color: root.hovered ? Theme.selected : Theme.raised
        border.width: root.visualFocus ? 2 : 1
        border.color: root.visualFocus ? Theme.text : Theme.line
    }
    delegate: ItemDelegate {
        id: option
        required property int index
        required property string modelData
        width: ListView.view.width
        highlighted: root.highlightedIndex === index
        contentItem: Text { text: option.modelData; color: Theme.text; font: root.font; elide: Text.ElideMiddle }
        background: Rectangle { color: option.highlighted ? Theme.selected : "transparent" }
    }
    popup: Popup {
        y: root.height
        width: root.width
        padding: 1
        implicitHeight: Math.min(contentItem.implicitHeight + 2, 320)
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: root.popup.visible ? root.delegateModel : null
        }
        background: Rectangle { color: Theme.raised; border.color: Theme.line }
    }
}
