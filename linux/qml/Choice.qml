import QtQuick
import QtQuick.Controls

ComboBox {
    id: root
    implicitHeight: 32
    implicitWidth: 190
    leftPadding: 12
    font.pixelSize: 13
    contentItem: Text {
        text: root.displayText
        color: "white"
        font: root.font
        elide: Text.ElideMiddle
        verticalAlignment: Text.AlignVCenter
    }
    indicator: Text {
        x: root.width - width - 12
        anchors.verticalCenter: parent.verticalCenter
        text: "▾"
        color: "#91a6ba"
    }
    background: Rectangle {
        radius: 10
        color: root.hovered ? "#1d2835" : "#111821"
        border.width: root.visualFocus ? 2 : 0
        border.color: "#38dbff"
    }
    delegate: ItemDelegate {
        id: option
        required property int index
        required property string modelData
        width: ListView.view.width
        highlighted: root.highlightedIndex === index
        contentItem: Text { text: option.modelData; color: "white"; font: root.font; elide: Text.ElideMiddle }
        background: Rectangle { color: option.highlighted ? "#26384a" : "transparent" }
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
        background: Rectangle { radius: 10; color: "#17212d"; border.color: "#2a3948" }
    }
}
