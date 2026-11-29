pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design
Design.WorkbenchDialog {
    id: dialog
    title: "聊天显示设置"
    modal: true; parent: Overlay.overlay; anchors.centerIn: parent
    standardButtons: Dialog.Close
    contentItem: ScrollView {
        clip: true; contentWidth: availableWidth
        implicitHeight: Math.min(body.implicitHeight,dialog.maximumBodyHeight)
        ColumnLayout {
            id: body
            width: parent.width; spacing: 12
            Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: Design.UiText.get("全局保存。宽度和行距即时应用；折叠偏好用于新加载的工具分组，保留已经手动展开或收起的状态。"); color: Design.Theme.secondary }
            Label { text: Design.UiText.get("正文最大宽度") + " · " + Design.ChatPreferences.textWidth + " px" }
            Slider { Layout.fillWidth: true; from:480; to:1100; stepSize:20; value:Design.ChatPreferences.textWidth; Accessible.name: Design.UiText.get("正文最大宽度"); onMoved: if (!pressed) Design.ChatPreferences.setWidth(value); onPressedChanged: if (!pressed) Design.ChatPreferences.setWidth(value) }
            Label { text: Design.UiText.get("正文行距") + " · " + Design.ChatPreferences.linePercent + "%" }
            Slider { Layout.fillWidth: true; from:120; to:200; stepSize:10; value:Design.ChatPreferences.linePercent; Accessible.name: Design.UiText.get("正文行距"); onMoved: if (!pressed) Design.ChatPreferences.setSpacing(value); onPressedChanged: if (!pressed) Design.ChatPreferences.setSpacing(value) }
            Label { text: Design.UiText.get("新工具分组默认状态") }
            Design.DialogSelect { Layout.fillWidth: true; model:["展开","折叠"]; translateOptions:true; currentIndex:Design.ChatPreferences.foldMode-1; onActivated:Design.ChatPreferences.setFold(currentIndex+1) }
            Label { text: Design.UiText.get("新消息跟随") }
            Design.DialogSelect { Layout.fillWidth: true; model:["在底部时自动跟随","手动回到最新消息"]; translateOptions:true; currentIndex:Design.ChatPreferences.followMode-1; onActivated:Design.ChatPreferences.setFollow(currentIndex+1) }
            Label { Layout.fillWidth: true; wrapMode:Text.Wrap; text:Design.UiText.get("手动上滚始终暂停自动跟随。回到最新消息只负责定位，不修改滚轮速度和惯性。"); color:Design.Theme.secondary }
            Design.DialogAction { text:Design.UiText.get("恢复聊天默认设置"); onClicked:Design.ChatPreferences.reset() }
        }
    }
}
