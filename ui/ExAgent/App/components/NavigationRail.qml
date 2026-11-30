pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import ExAgent.App as Design

Rectangle {
    id: root
    signal agentCenterRequested(var anchor)
    signal connectionsRequested(var anchor)
    signal settingsRequested(var anchor)
    signal terminalRequested()
    signal sidebarRequested()
    signal activityRequested()
    signal jumpRequested()
    signal inboxRequested()
    signal browserRequested()
    property int unread: 0
    property int pendingCount: 0
    color: Design.Theme.tokens.rail
    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: 12; anchors.bottomMargin: 10
        spacing: 10
        Repeater {
            model: ["home", "search", "clock", "bell", "globe"]
            delegate: Design.IconButton {
                id: button
                required property string modelData
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 36; implicitHeight: 34
                iconName: modelData
                tooltip: modelData === "home" ? Design.UiText.get("显示或收起导航") : modelData === "clock" ? Design.UiText.get("工作区活动") : modelData === "search" ? Design.UiText.get("跳转工作树或会话") : modelData === "bell" ? Design.UiText.get("通知") : modelData === "globe" ? Design.UiText.get("工作区浏览器") : "导航展示 · " + modelData
                onClicked: {
                    if (modelData === "globe") root.browserRequested()
                    else if (modelData === "home") root.sidebarRequested()
                    else if (modelData === "clock") root.activityRequested()
                    else if (modelData === "search") root.jumpRequested()
                    else if (modelData === "bell") root.inboxRequested()
                }
                Rectangle {
                    readonly property int count: button.modelData === "clock" ? root.pendingCount : button.modelData === "bell" ? root.unread : 0
                    visible: count > 0
                    anchors.right: parent.right; anchors.top: parent.top
                    width: Math.max(16, countText.implicitWidth + 6); height: 16; radius: 8
                    color: Design.Theme.accent
                    Text { id: countText; anchors.centerIn: parent; text: parent.count; color: Design.Theme.onAccent; font.pixelSize: 10 }
                }
            }
        }
        Design.IconButton { id: agentEntry; Layout.alignment: Qt.AlignHCenter; iconName: "activity"; tooltip: Design.UiText.get("Agent 中心"); onClicked: root.agentCenterRequested(agentEntry) }
        Design.IconButton { id: connectionsEntry; Layout.alignment: Qt.AlignHCenter; iconName: "link"; tooltip: Design.UiText.get("连接与共享"); onClicked: root.connectionsRequested(connectionsEntry) }
        Design.IconButton { Layout.alignment: Qt.AlignHCenter; iconName: "terminal"; tooltip: Design.UiText.get("工作区终端"); onClicked: root.terminalRequested() }
        Item { Layout.fillHeight: true }
        Design.IconButton { id: settingsEntry; Layout.alignment: Qt.AlignHCenter; iconName: "settings"; tooltip: Design.UiText.get("设置"); onClicked: root.settingsRequested(settingsEntry) }
        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: 25; implicitHeight: 25; radius: 13; color: Design.Theme.accent
            Text { anchors.centerIn: parent; text: "JH"; color: Design.Theme.onAccent; font.pixelSize: 9 }
        }
    }
}
