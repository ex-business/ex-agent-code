pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import ExAgent.Chat
import ExAgent.App as Design

// 项目页优先展示仓库与工作目录；会话按需展开，不隐式创建或运行任务。
ScrollView {
    id: root
    required property ChatController controller
    signal employeeRequested(string member,string project,string task)
    function inspectEmployeeTask(workflow,task){showRequirements=true;taskPane.inspectVersionExecution(workflow,task)}
    signal filesRequested()
    signal teamRequested(bool projectOnly)
    signal newProjectRequested()
    readonly property var allRows: controller.projects.rows
    readonly property var project: allRows.find(row => row.kind === ProjectNavigator.ProjectRow && row.project === controller.currentProjectId) || ({})
    readonly property bool gallery: controller.currentProjectId === "inbox"
    readonly property bool group: project.organizationKind === 2
    readonly property var repositories: allRows.filter(row => row.kind === ProjectNavigator.ProjectRow && !row.sampleGroup && row.project !== "inbox" && (root.gallery ? !row.parentGroup : row.parentGroup === controller.currentProjectId))
    readonly property var visibleRepositories: repositories.filter(row => (row.title || "").toLowerCase().includes(projectSearch.text.trim().toLowerCase()))
    readonly property var workspaces: allRows.filter(row => row.kind === ProjectNavigator.WorkspaceRow && row.project === controller.currentProjectId)
    readonly property var taskSessions: new Set((controller.teamRuntime ? controller.teamRuntime.data.bindings || [] : []).filter(b => b.project === controller.currentProjectId).map(b => b.session))
    readonly property var conversations: allRows.filter(row => row.kind === ProjectNavigator.SessionRow && !taskSessions.has(row.session) && !row.sample && row.project === controller.currentProjectId && (!controller.currentWorkspaceId || row.workspace === controller.currentWorkspaceId))
    property alias selectedWorkflow: taskPane.selectedWorkflow
    property alias selectedRequirement: taskPane.selectedRequirement
    readonly property bool taskActive: (!!taskPane.selectedWorkflow || !!taskPane.selectedRequirement) && !root.gallery && !root.group
    readonly property bool boardActive: !gallery && !group && !showRequirements && !taskActive
    property var selectedNode: ({})
    readonly property bool nodeActive: !!selectedNode.id
    readonly property bool detailActive: taskActive || boardActive || nodeActive
    TeamDirectory { id: taskDirectory; projects: root.controller.projects }
    onVisibleChanged: if (visible) taskDirectory.reload()
    property bool showRequirements: false
    property bool showConversations: false
    property int conversationLimit: 30
    onConversationsChanged: conversationLimit = 30
    Connections { target: root.controller; function onWorkspaceChanged() { root.showConversations = false; root.selectedNode=({}); projectSearch.clear() } }
    function addWorkspace() {
        if (root.group) folders.present(root.controller.currentProjectId)
        else { folder.projectId = root.controller.currentProjectId; folder.open() }
    }
    FolderDialog {
        id: folder
        property string projectId
        title: Design.UiText.get("添加工作区目录")
        onAccepted: root.controller.projects.bindWorkspace(projectId, selectedFolder)
    }
    Design.FolderWorkspaceDialog { id: folders; chat: root.controller }
    Design.ProjectTaskDialog { id: task; navigator: root.controller.projects }
    Design.ContextMenu {
        id: tools
        Design.ContextMenuItem { text: Design.UiText.get(root.gallery ? "团队工作台" : "当前项目团队"); onTriggered: root.teamRequested(!root.gallery) }
        Design.ContextMenuItem { visible: root.gallery; text: Design.UiText.get("添加工作区目录"); enabled: root.controller.projects.writable; onTriggered: root.addWorkspace() }
        MenuSeparator {}
        Design.ContextMenuItem { text: Design.UiText.get(root.showConversations ? "收起记录" : "会话记录"); onTriggered: root.showConversations = !root.showConversations }
    }
    clip: true; contentWidth: availableWidth
    ColumnLayout {
        width: Math.max(0, Math.min(root.taskActive ? 920 : 1100, root.availableWidth - 36)); x: Math.max(18, (root.availableWidth - width) / 2); spacing: 18
        Item { implicitHeight: 6 }
        GridLayout {
            visible: !root.taskActive && !root.nodeActive; Layout.fillWidth: true; columns: root.availableWidth < 700 ? 1 : 2; columnSpacing: 18; rowSpacing: 12
            Design.WorkbenchPageHeader { Layout.fillWidth: true; heading: root.gallery ? Design.UiText.get("项目") : (root.project.title || "") }
            Flow {
                visible: !root.boardActive
                Layout.alignment: root.availableWidth < 700 ? Qt.AlignLeft : Qt.AlignRight; spacing: 8
                Layout.preferredWidth: primaryAction.implicitWidth + more.implicitWidth + spacing + (browseAction.visible ? browseAction.implicitWidth + spacing : 0)
                Layout.minimumWidth: 0; Layout.maximumWidth: Math.max(0, root.availableWidth - 36)
                Design.DialogAction {
                    id: primaryAction; primary: root.gallery || root.group; text: Design.UiText.get(root.gallery ? "新建项目" : root.group ? "文件夹工作区…" : "添加目录")
                    enabled: root.controller.projects.writable
                    onClicked: { if(root.gallery)root.newProjectRequested(); else root.addWorkspace() }
                }
                Design.DialogAction { id: browseAction; visible: !root.gallery && !!root.controller.workspacePath; text: Design.UiText.get("浏览文件"); onClicked: root.filesRequested() }
                Design.DialogAction { id: more; quiet: true; text: Design.UiText.get("更多工具"); onClicked: tools.popup(more, 0, more.height) }
            }
        }
        Label { visible: !!root.controller.errorMessage; text: Design.UiText.error(root.controller.errorMessage); Layout.fillWidth: true; wrapMode: Text.Wrap; color: Design.Theme.warning; textFormat: Text.PlainText }
        RowLayout {
            visible: root.gallery || root.group; Layout.fillWidth: true; spacing: 12
            Label { text: Design.UiText.get(root.group ? "成员仓库" : "项目") + " · " + root.visibleRepositories.length; color: Design.Theme.text; font.pixelSize: 15; font.weight: Font.DemiBold; Layout.fillWidth: true }
            Design.DialogInput { id: projectSearch; Layout.preferredWidth: Math.min(250, root.availableWidth * 0.45); maximumLength: 120; placeholderText: Design.UiText.get("搜索项目"); Accessible.name: placeholderText }
        }
        Repeater {
            model: root.gallery || root.group ? root.visibleRepositories : []
            delegate: Design.ProjectEntryCard {
                required property var modelData
                Layout.fillWidth: true; implicitHeight: 72
                title: modelData.title; detail: Design.UiText.get("进入项目工作台"); iconName: modelData.organizationKind === 2 ? "workspace" : "folder"
                onClicked: root.controller.openProject(modelData.project, "")
            }
        }
        Design.WorkbenchEmptyState {
            visible: (root.gallery || root.group) && !root.visibleRepositories.length; Layout.fillWidth: true
            heading: Design.UiText.get(projectSearch.text.trim() ? "没有匹配的项目" : root.group ? "尚未添加成员仓库" : "从一个项目开始")
            description: Design.UiText.get(projectSearch.text.trim() ? "尝试其他项目名称。" : root.group ? "添加文件夹工作区，组织这个项目组的仓库。" : "把目录、任务和会话放在同一个项目下。")
            actionText: Design.UiText.get(projectSearch.text.trim() ? "清除搜索" : root.group ? "文件夹工作区…" : "新建项目")
            actionEnabled: !!projectSearch.text.trim() || root.controller.projects.writable
            onActionRequested: { if(projectSearch.text.trim())projectSearch.clear(); else if(root.group)root.addWorkspace(); else root.newProjectRequested() }
        }
        Label { visible: !root.detailActive && !root.gallery && !!root.controller.workspacePath; Layout.fillWidth: true; text: Design.UiText.get("工作目录") + " · " + root.controller.workspacePath; textFormat: Text.PlainText; elide: Text.ElideMiddle; color: Design.Theme.secondary }
        Flow {
            visible: !root.gallery && !root.group && !root.taskActive && !root.nodeActive; Layout.fillWidth: true; spacing: 8
            Design.DialogAction { text: Design.UiText.get("版本看板"); primary: !root.showRequirements; quiet: root.showRequirements; onClicked: root.showRequirements=false }
            Design.DialogAction { text: Design.UiText.get("项目需求"); primary: root.showRequirements; quiet: !root.showRequirements; onClicked: root.showRequirements=true }
        }
        Design.ProjectVersionBoard {
            id: versionBoard; visible: !root.gallery && !root.group && !root.showRequirements && !root.taskActive && !root.nodeActive; Layout.fillWidth: true; controller: root.controller
            onNodeRequested:(release,record)=>root.selectedNode=({release:release,id:record.id,phase:record.phase,title:record.title})
            onRequirementsRequested: root.showRequirements=true
            onRequirementRequested: (requirement,revision) => {root.showRequirements=true;taskPane.selectedRequirement=requirement;taskPane.selectedRequirementRevision=revision}
            onExecutionRequested: (workflow,task) => {root.showRequirements=true;taskPane.inspectVersionExecution(workflow,task)}
        }
        Design.NodeWorkbench {
            visible:root.nodeActive;Layout.fillWidth:true;controller:root.controller;viewportHeight:root.availableHeight
            projectTitle:root.project.title || "";versionName:versionBoard.selected.name || ""
            releaseId:root.selectedNode.release || "";taskId:root.selectedNode.id || ""
            attempts:(versionBoard.selected.tasks || []).filter(t=>t.phase===root.selectedNode.phase && t.title===root.selectedNode.title).map((t,index)=>Object.assign({},t,{label:Design.UiText.format("第 %1 次执行",[index+1])+" · "+Qt.formatDateTime(new Date(t.createdAt),"MM-dd hh:mm")}))
            onEmployeeRequested:(member,project,task)=>root.employeeRequested(member,project,task)
            onAttemptRequested:task=>root.selectedNode=Object.assign({},root.selectedNode,{id:task})
            onBackRequested:root.selectedNode=({})
            onExecutionRequested:(workflow,task)=>{root.selectedNode=({});root.showRequirements=true;taskPane.inspectVersionExecution(workflow,task)}
        }
        Design.ProjectTaskPane { id: taskPane; visible: !root.nodeActive && !root.gallery && !root.group && (root.showRequirements || root.taskActive); Layout.fillWidth: true; controller: root.controller; configuration: taskDirectory.data; onConfigureRequested: root.teamRequested(true) }
        RowLayout {
            visible: !root.detailActive && ((!root.gallery && !root.group) || root.workspaces.length > 0); Layout.fillWidth: true; spacing: 12
            Label { text: Design.UiText.get(root.gallery ? "未归档工作区" : "工作目录与工作树") + " · " + root.workspaces.length; color: Design.Theme.text; font.pixelSize: 15; font.weight: Font.DemiBold; Layout.fillWidth: true }
            Repeater {
                model: !root.group && root.controller.currentWorkspaceId ? root.controller.projects.taskProviders : []
                delegate: Design.DialogAction {
                    required property var modelData
                    text: Design.UiText.get(modelData.title); enabled: root.controller.projects.writable
                    onClicked: { task.provider=modelData.id; task.title=modelData.title; task.project=root.controller.currentProjectId; task.initialWorkspace=root.controller.currentWorkspaceId; task.open() }
                }
            }
        }
        Repeater {
            model: root.detailActive ? [] : root.workspaces
            delegate: Design.ProjectEntryCard {
                required property var modelData
                Layout.fillWidth: true; implicitHeight: 72
                title: modelData.launch?.name || modelData.title; detail: modelData.path; iconName: "branch"
                checked: modelData.workspace === root.controller.currentWorkspaceId
                badge: modelData.launch?.name ? (modelData.state === 2 ? Design.UiText.get("已清理") : modelData.state === 1 ? Design.UiText.get("已归档") : "") : ""
                onClicked: root.controller.openProject(modelData.project, modelData.workspace)
            }
        }
        Design.WorkbenchEmptyState {
            visible: !root.detailActive && !root.gallery && !root.group && !root.workspaces.length; Layout.fillWidth: true; iconName: "branch"
            heading: Design.UiText.get("还没有工作目录")
            description: Design.UiText.get("添加目录后，可浏览文件或创建独立任务工作树。")
            actionText: Design.UiText.get(root.group ? "文件夹工作区…" : "添加工作区目录"); actionEnabled: root.controller.projects.writable
            onActionRequested: root.addWorkspace()
        }
        Rectangle { visible: !root.detailActive && ((!root.gallery && !root.group) || root.conversations.length > 0 || root.showConversations); Layout.fillWidth: true; implicitHeight: 1; color: Design.Theme.border; Layout.topMargin: 6 }
        RowLayout {
            visible: !root.detailActive && ((!root.gallery && !root.group) || root.conversations.length > 0 || root.showConversations); Layout.fillWidth: true
            Label { text: Design.UiText.get(root.gallery ? "未归档会话" : "其他项目会话") + " · " + root.conversations.length; color: Design.Theme.secondary; Layout.fillWidth: true; elide: Text.ElideRight }
            Design.DialogAction { text: Design.UiText.get(root.showConversations ? "收起记录" : "展开记录"); quiet: true; onClicked: root.showConversations = !root.showConversations }
        }
        Flow {
            visible: !root.detailActive && root.showConversations; Layout.fillWidth: true; spacing: 6
            Design.DialogAction { text: Design.UiText.get("新建项目会话"); enabled: root.controller.projects.writable && (!root.group || !!root.controller.currentWorkspaceId); onClicked: root.controller.newGroupSession(root.controller.currentProjectId,root.controller.currentWorkspaceId) }
            Design.DialogAction { visible: !!root.controller.currentWorkspaceId; text: Design.UiText.get("全部项目会话"); onClicked: { root.controller.openProject(root.controller.currentProjectId); root.showConversations=true } }
        }
        Repeater {
            model: !root.detailActive && root.showConversations ? root.conversations.slice(0,root.conversationLimit) : []
            delegate: Design.ProjectEntryCard {
                required property var modelData
                Layout.fillWidth: true; title: modelData.title
                detail: root.workspaces.find(w => w.workspace === modelData.workspace)?.title || Design.UiText.get("未绑定工作树"); iconName: "chat"
                onClicked: root.controller.selectSession(modelData.session)
            }
        }
        Design.DialogAction { visible: !root.detailActive && root.showConversations && root.conversationLimit < root.conversations.length; text: Design.UiText.get("显示更多会话"); onClicked: root.conversationLimit += 30 }
        Label { visible: !root.detailActive && root.showConversations && !root.conversations.length; text: Design.UiText.get("此项目还没有会话，按需新建，不会自动生成聊天。"); Layout.fillWidth: true; wrapMode: Text.Wrap; color: Design.Theme.secondary }
        Item { implicitHeight: 10 }
    }
}
