pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import ExAgent.App as Design

// 灯箱图标使用独立的高对比样式，命中区域固定，不受图片颜色影响。
AbstractButton {
    id: control
    property string iconName: "close"
    property string tooltip: ""
    implicitWidth: 36; implicitHeight: 36
    transform: Design.PressFeedback { button: control }
    hoverEnabled: true
    Accessible.name: tooltip
    ToolTip.visible: hovered; ToolTip.text: tooltip; ToolTip.delay: 450
    contentItem: Item { Design.Icon { anchors.centerIn: parent; name: control.iconName; width: 19; height: 19; color: control.enabled ? Design.Theme.mediaTokens.text : Design.Theme.mediaTokens.muted } }
    background: Rectangle { radius: 18; color: control.down ? Design.Theme.mediaTokens.selected : control.hovered || control.activeFocus ? Design.Theme.mediaTokens.border : Design.Theme.mediaTokens.surface; border.color: control.activeFocus ? Design.Theme.mediaTokens.text : Design.Theme.mediaTokens.border }
    HoverHandler { cursorShape: Qt.PointingHandCursor; enabled: control.enabled }
}
