pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design

// 预览只画少量色块，不实例化聊天或编辑器，切换主题不重建业务内容。
AbstractButton {
    id: card
    required property var themeData
    property bool selected: false
    readonly property var colors: themeData.colors
    implicitHeight: 132
    hoverEnabled: true
    Accessible.name: Design.UiText.get(themeData.name)
    Accessible.checkable: true
    Accessible.checked: selected
    background: Rectangle {
        radius: Design.Theme.controlRadius + 2
        color: card.colors.background
        border.width: card.selected || card.visualFocus ? 2 : 1
        border.color: card.selected || card.visualFocus ? Design.Theme.accent : card.hovered ? Design.Theme.secondary : Design.Theme.border
    }
    contentItem: ColumnLayout {
        spacing: 0
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            Rectangle { x: 10; y: 10; width: 40; height: parent.height - 16; radius: 4; color: card.colors.sidebar
                Repeater { model: 3; Rectangle { required property int index; x: 7; y: 10 + index * 13; width: 26; height: 5; radius: 2; color: index === 0 ? card.colors.selected : card.colors.border } }
            }
            Column { x: 62; y: 16; width: parent.width - 78; spacing: 8
                Rectangle { width: parent.width * 0.55; height: 7; radius: 3; color: card.colors.text; opacity: 0.8 }
                Rectangle { width: parent.width * 0.9; height: 5; radius: 2; color: card.colors.secondary; opacity: 0.5 }
                Rectangle { width: parent.width; height: 24; radius: 5; color: card.colors.code
                    Rectangle { x: 8; y: 10; width: parent.width * 0.6; height: 4; radius: 2; color: card.colors.accent }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.margins: 12
            Text { Layout.fillWidth: true; text: Design.UiText.get(card.themeData.name); textFormat: Text.PlainText; color: card.colors.text; font.pixelSize: Design.Theme.bodySize; font.weight: card.selected ? Font.DemiBold : Font.Normal; elide: Text.ElideRight }
            Design.Icon { name: "check"; visible: card.selected; color: card.colors.accent; implicitWidth: 16; implicitHeight: 16 }
        }
    }
}
