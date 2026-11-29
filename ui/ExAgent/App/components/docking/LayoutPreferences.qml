pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design

Design.WorkbenchDialog {
    id: dialog
    required property var host
    title: "布局设置"
    modal: true; parent: Overlay.overlay; anchors.centerIn: parent
    standardButtons: Dialog.Close
    contentItem: ScrollView {
        clip: true
        contentWidth: availableWidth
        implicitHeight: Math.min(content.implicitHeight, dialog.maximumBodyHeight)
        ColumnLayout {
        id: content
        width: parent.width
        spacing: 12
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: Design.UiText.get("覆盖顺序：当前工作区布局 → 全局默认布局 → 内置布局。移动和显隐会自动保存到当前工作区。") ; color: Design.Theme.secondary }
        Label { text: Design.UiText.get("布局预设"); font.weight: Font.DemiBold }
        Repeater {
            model: [{id:0,title:"标准三栏"},{id:1,title:"专注聊天"},{id:2,title:"聊天与文件并排"}]
            delegate: Design.DialogAction {
                required property var modelData
                Layout.fillWidth: true
                text: Design.UiText.get(modelData.title)
                onClicked: dialog.host.applyPreset(modelData.id)
            }
        }
        Design.DialogCheckBox { text: Design.UiText.get("显示项目导航"); checked: !dialog.host.hidden.includes("navigation"); onToggled: dialog.host.togglePanel("navigation") }
        Design.DialogCheckBox { text: Design.UiText.get("显示文件面板"); checked: !dialog.host.hidden.includes("files"); onToggled: dialog.host.togglePanel("files") }
        Design.DialogAction { text: Design.UiText.get("调整分屏与面板位置"); onClicked: { dialog.host.arranging = true; dialog.close() } }
        Design.DialogAction { text: Design.UiText.get("将当前布局设为全局默认"); onClicked: dialog.host.saveGlobalDefault() }
        Design.DialogAction { text: Design.UiText.get("移除当前覆盖，使用全局默认"); onClicked: dialog.host.inheritDefault() }
        Design.DialogAction { text: Design.UiText.get("恢复当前工作区内置布局"); onClicked: dialog.host.resetLayout() }
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; visible: dialog.host.recoveryNotice.length > 0; text: dialog.host.recoveryNotice; color: Design.Theme.warning; textFormat: Text.PlainText }
        }
    }
}
