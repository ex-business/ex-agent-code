pragma ComponentBehavior: Bound
import QtQuick
import ExAgent.Chat
import ExAgent.App as Design

Design.ContextMenu {
    id: root
    required property ChatController controller
    signal mobileRequested()
    signal sshRequested()
    Design.ContextMenuItem { text: Design.UiText.get("移动接入"); iconName: "grid"; enabled: !!root.controller.mobile; onTriggered: root.mobileRequested() }
    Design.ContextMenuItem { text: Design.UiText.get("SSH 工作区"); iconName: "terminal"; enabled: !!root.controller.ssh; onTriggered: root.sshRequested() }
}
