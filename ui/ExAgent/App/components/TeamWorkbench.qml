pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.Chat
import ExAgent.App as Design

// 团队入口只组织已有模块；展示项目绑定不代表授予项目或模型执行权限。
ListView {
    id: root
    required property ChatController controller
    property int scope: 0 // 0全部团队，1当前项目。
    signal configurationRequested(string team)
    signal executionRequested()
    signal agentsRequested(var anchor)
    signal botsRequested()
    signal supervisionRequested()
    signal projectRequested(string project)
    readonly property var configuration: directory.data
    readonly property var projectRows: controller.projects.rows.filter(r => r.kind === ProjectNavigator.ProjectRow)
    // 一次汇总配置，滚动时不逐行重复扫描成员和项目绑定。
    readonly property var teams: {
        const rows=(configuration.teams || []).map(t => ({id:t.id,name:t.name,positionCount:0,memberCount:0,bindings:[]}))
        const index={}
        for (const row of rows) index[row.id]=row
        for (const p of configuration.positions || []) if (index[p.teamId]) index[p.teamId].positionCount++
        for (const m of configuration.members || []) if (index[m.teamId]) index[m.teamId].memberCount++
        for (const b of configuration.bindings || []) if (index[b.teamId]) index[b.teamId].bindings.push(b)
        return rows.filter(t => scope === 0 || t.bindings.some(b => b.projectId === controller.currentProjectId))
    }
    function refresh() { directory.reload() }
    function begin(projectOnly) { scope = projectOnly ? 1 : 0; refresh() }
    TeamDirectory { id: directory; projects: root.controller.projects }
    onVisibleChanged: if (visible) refresh()
    clip: true
    reuseItems: true
    cacheBuffer: 400
    spacing: 16
    model: teams
    ScrollBar.vertical: ScrollBar {}
    header: ColumnLayout {
        width: Math.max(0, root.width - 36); x: 18; spacing: 16
        Item { implicitHeight: 6 }
        Label { text: Design.UiText.get("团队工作台"); font.pixelSize: 23; font.weight: Font.DemiBold; color: Design.Theme.text }
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Design.Theme.secondary; text: Design.UiText.get("团队组织职位与成员，Agent 负责执行；项目访问继续遵循职级授权。") }
        Flow {
            Layout.fillWidth: true; spacing: 6
            Design.SidebarModeButton { text: Design.UiText.get("全部团队"); checked: root.scope === 0; onClicked: root.scope = 0 }
            Design.SidebarModeButton { text: Design.UiText.get("当前项目团队"); checked: root.scope === 1; enabled: !!root.controller.currentProjectId && root.controller.currentProjectId !== "inbox"; onClicked: root.scope = 1 }
        }
        Flow {
            Layout.fillWidth: true; spacing: 6
            Design.DialogAction { text: Design.UiText.get("团队配置"); onClicked: root.configurationRequested("") }
            Design.DialogAction { text: Design.UiText.get("团队执行工作台"); onClicked: root.executionRequested() }
            Design.DialogAction { id: agents; text: Design.UiText.get("Agent 执行工具"); onClicked: root.agentsRequested(agents) }
        }
        Label { visible: !!directory.error; Layout.fillWidth: true; wrapMode: Text.Wrap; text: directory.error; textFormat: Text.PlainText; color: Design.Theme.warning }
        Label { visible: !root.teams.length; Layout.fillWidth: true; wrapMode: Text.Wrap; text: Design.UiText.get(root.scope === 1 ? "当前项目尚未绑定团队，可在团队配置中设置项目绑定与职级授权。" : "尚未配置团队，从团队配置开始建立职位、职级和成员。"); color: Design.Theme.secondary }
    }
    delegate: Item {
                id: team
                required property var modelData
                readonly property var bindings: modelData.bindings
                width: root.width; height: card.implicitHeight
                ColumnLayout {
                id: card
                x: 18; width: Math.max(0, root.width - 36); spacing: 8
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Design.Theme.border }
                Label { Layout.fillWidth: true; text: team.modelData.name; textFormat: Text.PlainText; font.weight: Font.DemiBold; color: Design.Theme.text }
                Label { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Design.Theme.secondary; text: Design.UiText.format("职位 %1 · 成员 %2 · 项目绑定 %3", [team.modelData.positionCount, team.modelData.memberCount, team.bindings.length]) }
                Design.DialogAction { text: Design.UiText.get("配置团队"); onClicked: root.configurationRequested(team.modelData.id) }
                Flow {
                    Layout.fillWidth: true; spacing: 6
                    Repeater {
                        model: team.bindings
                        delegate: Design.DialogAction {
                            required property var modelData
                            readonly property var project: root.projectRows.find(p => p.project === modelData.projectId)
                            text: project ? project.title + (modelData.state === 1 ? "" : " · " + Design.UiText.get("未启用")) : Design.UiText.get("项目不可用")
                            enabled: !!project
                            onClicked: root.projectRequested(modelData.projectId)
                        }
                    }
                }
                }
    }
    footer: ColumnLayout {
        x: 18; width: Math.max(0, root.width - 36); spacing: 16
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Design.Theme.border }
        Label { text: Design.UiText.get("协作与自动化"); color: Design.Theme.text; font.weight: Font.DemiBold }
        Flow {
            Layout.fillWidth: true; spacing: 6
            Design.DialogAction { text: Design.UiText.get("本机 Bot"); enabled: !!root.controller.bots; onClicked: root.botsRequested() }
            Design.DialogAction { text: Design.UiText.get("监督任务"); enabled: root.controller.projects.writable && !root.controller.previewMode; onClicked: root.supervisionRequested() }
        }
    }
}
