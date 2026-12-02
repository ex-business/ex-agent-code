pragma ComponentBehavior: Bound
import QtQuick
import ExAgent.Chat
import ExAgent.App as Design

Design.ContextMenu {
    id: root
    required property ChatController controller
    signal teamRequested()
    signal historyRequested()
    signal launchRequested()
    signal activityRequested()
    signal botsRequested()
    signal supervisionRequested()
    Design.ContextMenuItem { text: Design.UiText.get("微型团队"); iconName: "agent"; onTriggered: root.teamRequested() }
    Design.ContextMenuItem { text: Design.UiText.get("Agent 历史"); iconName: "clock"; onTriggered: root.historyRequested() }
    Design.ContextMenuItem { text: Design.UiText.get("启动终端 Agent"); iconName: "terminal"; onTriggered: root.launchRequested() }
    Design.ContextMenuItem { text: Design.UiText.get("执行与审批"); iconName: "activity"; onTriggered: root.activityRequested() }
    Design.ContextMenuItem { text: Design.UiText.get("本机 Bot"); iconName: "bot"; enabled: !!root.controller.bots; onTriggered: root.botsRequested() }
    Design.ContextMenuItem { text: Design.UiText.get("监督任务"); iconName: "branch"; enabled: root.controller.projects.writable && !root.controller.previewMode; onTriggered: root.supervisionRequested() }
}
