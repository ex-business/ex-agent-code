pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import ExAgent.Chat
import ExAgent.App as Design

// 项目工作台只导航已有资源；打开项目或工作树不隐式创建会话或启动Agent。
ScrollView {
    id: root
    required property ChatController controller
    signal filesRequested()
    signal teamRequested(bool projectOnly)
    signal newProjectRequested()
    readonly property var allRows: controller.projects.rows
    readonly property var project: allRows.find(row => row.kind === ProjectNavigator.ProjectRow && row.project === controller.currentProjectId) || ({})
    readonly property bool gallery: controller.currentProjectId === "inbox"
    readonly property bool group: project.organizationKind === 2
    readonly property var repositories: allRows.filter(row => row.kind === ProjectNavigator.ProjectRow && !row.sampleGroup && row.project !== "inbox" && (root.gallery ? !row.parentGroup : row.parentGroup === controller.currentProjectId))
    readonly property var workspaces: allRows.filter(row => row.kind === ProjectNavigator.WorkspaceRow && row.project === controller.currentProjectId)
    readonly property var conversations: allRows.filter(row => row.kind === ProjectNavigator.SessionRow && !row.sample && row.project === controller.currentProjectId && (!controller.currentWorkspaceId || row.workspace === controller.currentWorkspaceId))
    property bool showConversations: false
    property int conversationLimit: 30
    onConversationsChanged: conversationLimit = 30
    Connections { target: root.controller; function onWorkspaceChanged() { root.showConversations = false } }
    clip: true; contentWidth: availableWidth
    FolderDialog {
        id: folder
        property string projectId
        title: Design.UiText.get("添加工作区目录")
        onAccepted: root.controller.projects.bindWorkspace(projectId, selectedFolder)
    }
    Design.FolderWorkspaceDialog { id: folders; chat: root.controller }
    Design.ProjectTaskDialog { id: task; navigator: root.controller.projects }
    ColumnLayout {
        width: Math.max(0, root.availableWidth - 36); x: 18; spacing: 16
        Item { implicitHeight: 6 }
        Text { text: Design.UiText.get(root.gallery ? "项目工作台" : "项目") + (root.gallery ? "" : " · " + (root.project.title || "")); color: Design.Theme.text; font.pixelSize: 23; font.weight: Font.DemiBold; wrapMode: Text.Wrap; Layout.fillWidth: true }
        Text { text: Design.UiText.get("先选择项目与工作树，再使用文件、任务、团队或会话。"); color: Design.Theme.secondary; wrapMode: Text.Wrap; Layout.fillWidth: true }
        Flow {
            Layout.fillWidth: true; spacing: 6
            Design.DialogAction { visible: root.gallery; text: Design.UiText.get("新建项目"); enabled: root.controller.projects.writable; onClicked: root.newProjectRequested() }
            Design.DialogAction { text: Design.UiText.get(root.group ? "文件夹工作区…" : "添加工作区目录"); enabled: root.controller.projects.writable; onClicked: { if(root.group)folders.present(root.controller.currentProjectId);else {folder.projectId=root.controller.currentProjectId;folder.open()} } }
            Design.DialogAction { text: Design.UiText.get("浏览项目文件"); enabled: !!root.controller.workspacePath; onClicked: root.filesRequested() }
            Design.DialogAction { id: agents; text: Design.UiText.get(root.gallery ? "团队工作台" : "当前项目团队"); onClicked: root.teamRequested(!root.gallery) }
        }
        Text { visible: !!root.controller.errorMessage; text: root.controller.errorMessage; Layout.fillWidth: true; wrapMode: Text.Wrap; color: Design.Theme.warning }
        Text { visible: root.gallery || root.group; text: Design.UiText.get(root.gallery ? "项目" : "成员仓库"); color: Design.Theme.text; font.weight: Font.DemiBold }
        Repeater {
            model: root.gallery || root.group ? root.repositories : []
            delegate: Design.ProjectEntryCard { required property var modelData; Layout.fillWidth: true; title: modelData.title; detail: Design.UiText.get("进入项目工作台"); iconName: modelData.organizationKind === 2 ? "workspace" : "folder"; onClicked: root.controller.openProject(modelData.project, "") }
        }
        Label { visible: root.gallery && !root.repositories.length; text: Design.UiText.get("还没有项目，先创建项目或添加工作区目录。"); Layout.fillWidth: true; wrapMode: Text.Wrap; color: Design.Theme.secondary }
        RowLayout {
            Layout.fillWidth: true
            Text { text: Design.UiText.get("任务与工作树"); color: Design.Theme.text; font.weight: Font.DemiBold; Layout.fillWidth: true }
            Repeater {
                model: !root.group && root.controller.currentWorkspaceId ? root.controller.projects.taskProviders : []
                delegate: Design.DialogAction {
                    required property var modelData
                    text: Design.UiText.get(modelData.title); enabled: root.controller.projects.writable
                    onClicked: {task.provider=modelData.id;task.title=modelData.title;task.project=root.controller.currentProjectId;task.initialWorkspace=root.controller.currentWorkspaceId;task.open()}
                }
            }
        }
        Repeater {
            model: root.workspaces
            delegate: Design.ProjectEntryCard { required property var modelData; Layout.fillWidth: true; title: modelData.launch?.name || modelData.title; detail: modelData.path; iconName: "branch"; checked: modelData.workspace === root.controller.currentWorkspaceId; badge: modelData.launch?.name ? (modelData.state === 2 ? Design.UiText.get("已清理") : modelData.state === 1 ? Design.UiText.get("已归档") : "") : ""; onClicked: root.controller.openProject(modelData.project, modelData.workspace) }
        }
        Label { visible: !root.workspaces.length; text: Design.UiText.get("暂无工作树；添加目录后可创建独立任务工作树。"); Layout.fillWidth: true; wrapMode: Text.Wrap; color: Design.Theme.secondary }
        RowLayout {
            Layout.fillWidth: true
            Text { text: Design.UiText.get(root.gallery ? "未归档会话" : root.controller.currentWorkspaceId ? "当前工作树会话" : "项目会话") + " · " + root.conversations.length; color: Design.Theme.text; font.weight: Font.DemiBold; Layout.fillWidth: true; Layout.minimumWidth: 0; elide: Text.ElideRight }
            Design.DialogAction { text: Design.UiText.get(root.showConversations ? "收起记录" : "会话记录"); onClicked: root.showConversations = !root.showConversations }
        }
        Flow {
            visible: root.showConversations; Layout.fillWidth: true; spacing: 6
            Design.DialogAction { text: Design.UiText.get("新建项目会话"); enabled: root.controller.projects.writable && (!root.group || !!root.controller.currentWorkspaceId); onClicked: root.controller.newGroupSession(root.controller.currentProjectId, root.controller.currentWorkspaceId) }
            Design.DialogAction { visible: !!root.controller.currentWorkspaceId; text: Design.UiText.get("全部项目会话"); onClicked: { root.controller.openProject(root.controller.currentProjectId); root.showConversations = true } }
        }
        Repeater {
            model: root.showConversations ? root.conversations.slice(0, root.conversationLimit) : []
            delegate: Design.ProjectEntryCard { required property var modelData; Layout.fillWidth: true; title: modelData.title; detail: root.workspaces.find(w=>w.workspace===modelData.workspace)?.title || Design.UiText.get("未绑定工作树"); iconName: "chat"; onClicked: root.controller.selectSession(modelData.session) }
        }
        Design.DialogAction { visible: root.showConversations && root.conversationLimit < root.conversations.length; text: Design.UiText.get("显示更多会话"); onClicked: root.conversationLimit += 30 }
        Label { visible: root.showConversations && !root.conversations.length; text: Design.UiText.get(root.controller.currentWorkspaceId ? "当前工作树还没有会话，可新建或查看全部项目会话。" : "此项目还没有会话，按需新建，不会自动生成聊天。"); Layout.fillWidth: true; wrapMode: Text.Wrap; color: Design.Theme.secondary }
        Item { implicitHeight: 10 }
    }
}
