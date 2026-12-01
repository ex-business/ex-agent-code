pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design

ScrollView {
    id: pane
    required property var host
    property real maximumHeight: height
    signal arrangingRequested()
        clip: true
        contentWidth: availableWidth
        implicitHeight: Math.min(content.implicitHeight, pane.maximumHeight)
        ColumnLayout {
        id: content
        width: parent.width
        spacing: 12
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: Design.UiText.get("覆盖顺序：当前工作区布局 → 全局默认布局 → 内置布局。移动和显隐会自动保存到当前工作区。") ; color: Design.Theme.secondary }
        Label { text: Design.UiText.get("布局预设"); font.weight: Font.DemiBold }
        Repeater {
            model: [{id:0,title:"标准三栏"},{id:1,title:"专注项目"},{id:2,title:"工作台与文件并排"}]
            delegate: Design.DialogAction {
                required property var modelData
                Layout.fillWidth: true
                text: Design.UiText.get(modelData.title)
                onClicked: pane.host.applyPreset(modelData.id)
            }
        }
        Design.DialogCheckBox { text: Design.UiText.get("显示项目导航"); checked: !!pane.host.positions.panels["navigation"]; onToggled: { if (checked) pane.host.showPanel("navigation"); else pane.host.hidePanel("navigation") } }
        Design.DialogCheckBox { text: Design.UiText.get("显示文件面板"); checked: !!pane.host.positions.panels["files"]; onToggled: { if (checked) pane.host.showPanel("files"); else pane.host.hidePanel("files") } }
        Design.DialogAction { text: Design.UiText.get("调整分屏与面板位置"); onClicked: { pane.host.arranging = true; pane.arrangingRequested() } }
        Design.DialogAction { text: Design.UiText.get("将当前布局设为全局默认"); onClicked: pane.host.saveGlobalDefault() }
        Design.DialogAction { text: Design.UiText.get("移除当前覆盖，使用全局默认"); onClicked: pane.host.inheritDefault() }
        Design.DialogAction { text: Design.UiText.get("恢复当前工作区内置布局"); onClicked: pane.host.resetLayout() }
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; visible: pane.host.recoveryNotice.length > 0; text: pane.host.recoveryNotice; color: Design.Theme.warning; textFormat: Text.PlainText }
        }
    }
