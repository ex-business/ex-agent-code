pragma ComponentBehavior: Bound
import QtQuick
import ExAgent.Chat
import ExAgent.App as Design

Design.ContextMenu {
    id: root
    required property ChatController controller
    signal consoleRequested()
    signal botsRequested()
    signal supervisionRequested()
    Design.ContextMenuItem { text: Design.UiText.get("Agent 历史与终端…"); iconName: "terminal"; onTriggered: root.consoleRequested() }
    Design.ContextMenuItem { text: Design.UiText.get("本机 Bot"); iconName: "grid"; enabled: !!root.controller.bots; onTriggered: root.botsRequested() }
    Design.ContextMenuItem { text: Design.UiText.get("监督任务"); iconName: "activity"; enabled: root.controller.projects.writable && !root.controller.previewMode; onTriggered: root.supervisionRequested() }
}
