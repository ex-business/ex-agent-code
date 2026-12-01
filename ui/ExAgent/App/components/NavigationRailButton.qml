pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design

// 主模块入口始终有文字，不让图形相近的图标承担全部导航含义。
AbstractButton {
    id: root
    required property string caption
    required property string iconName
    property string hint: caption
    property int badgeCount: 0
    implicitWidth: 56; implicitHeight: 52
    hoverEnabled: true; activeFocusOnTab: true
    Accessible.name: hint
    transform: Design.PressFeedback { button: root }
    HoverHandler { cursorShape: Qt.PointingHandCursor; enabled: root.enabled }
    ToolTip.visible: hovered; ToolTip.text: hint; ToolTip.delay: 500
    background: Rectangle { radius: Design.Theme.controlRadius; color: root.checked ? Design.Theme.selected : root.hovered ? Design.Theme.hover : "transparent"; border.color: root.visualFocus ? Design.Theme.accent : "transparent" }
    contentItem: ColumnLayout {
        spacing: 3
        Design.Icon { Layout.alignment: Qt.AlignHCenter; name: root.iconName; color: root.checked ? Design.Theme.accent : Design.Theme.secondary; implicitWidth: 19; implicitHeight: 19 }
        Text { Layout.fillWidth: true; Layout.minimumWidth: 0; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: root.caption; color: Design.Theme.text; font.family: Design.Theme.font; font.pixelSize: Math.max(10, Design.Theme.bodySize - 3) }
    }
    Rectangle {
        visible: root.badgeCount > 0
        anchors.top: parent.top; anchors.right: parent.right
        width: Math.max(16,label.implicitWidth+6); height: 16; radius: 8; color: Design.Theme.accent
        Text { id: label; anchors.centerIn: parent; text: root.badgeCount > 99 ? "99+" : root.badgeCount; color: Design.Theme.onAccent; font.pixelSize: 9 }
    }
}
