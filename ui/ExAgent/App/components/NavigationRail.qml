pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import ExAgent.App as Design

Rectangle {
    id: root
    signal projectRequested()
    signal agentCenterRequested(var anchor)
    signal workspaceRequested(var anchor)
    signal connectionsRequested(var anchor)
    signal settingsRequested(var anchor)
    signal jumpRequested()
    signal inboxRequested()
    property int unread: 0
    property int pendingCount: 0
    // 0项目、1Agent菜单、2工作区菜单、3连接菜单；仅表示导航呈现，不改变业务状态。
    property int activeSection: 0
    implicitWidth: 64
    color: Design.Theme.tokens.rail
    ColumnLayout {
        anchors.fill: parent; anchors.topMargin: 10; anchors.bottomMargin: 10; spacing: 5
        Design.BrandMark { Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 36; Layout.preferredHeight: 36; Layout.bottomMargin: 4 }
        Design.NavigationRailButton { Layout.alignment: Qt.AlignHCenter; caption: Design.UiText.get("项目"); iconName: "folder"; hint: Design.UiText.get("项目工作台"); checked: root.activeSection === 0; onClicked: root.projectRequested() }
        Design.NavigationRailButton { Layout.alignment: Qt.AlignHCenter; caption: Design.UiText.get("搜索"); iconName: "search"; hint: Design.UiText.get("快速跳转项目资源"); onClicked: root.jumpRequested() }
        Rectangle { Layout.alignment: Qt.AlignHCenter; implicitWidth: 26; implicitHeight: 1; color: Design.Theme.border; Layout.topMargin: 4; Layout.bottomMargin: 4 }
        Design.NavigationRailButton { id: agents; Layout.alignment: Qt.AlignHCenter; caption: "Agent"; iconName: "agent"; hint: Design.UiText.get("Agent 中心"); badgeCount: root.pendingCount; checked: root.activeSection === 1; onClicked: root.agentCenterRequested(agents) }
        Design.NavigationRailButton { id: workspace; Layout.alignment: Qt.AlignHCenter; caption: Design.UiText.get("工作区"); iconName: "workspace"; hint: Design.UiText.get("工作区工具"); checked: root.activeSection === 2; onClicked: root.workspaceRequested(workspace) }
        Design.NavigationRailButton { id: connections; Layout.alignment: Qt.AlignHCenter; caption: Design.UiText.get("连接"); iconName: "connections"; hint: Design.UiText.get("连接与共享"); checked: root.activeSection === 3; onClicked: root.connectionsRequested(connections) }
        Item { Layout.fillHeight: true }
        Design.NavigationRailButton { Layout.alignment: Qt.AlignHCenter; caption: Design.UiText.get("通知"); iconName: "bell"; badgeCount: root.unread; onClicked: root.inboxRequested() }
        Design.NavigationRailButton { id: settings; Layout.alignment: Qt.AlignHCenter; caption: Design.UiText.get("设置"); iconName: "settings"; onClicked: root.settingsRequested(settings) }
    }
}
