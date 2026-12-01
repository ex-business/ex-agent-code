pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import ExAgent.App as Design
import ExAgent.Chat

Rectangle {
    id: root
    required property ChatController controller
    signal collapseRequested()
    property alias searchField: searchInput
    property var sleepingWorkspaces: []
    property var folded: ({})
    property int navigationMode: 0 // 0正式项目、1最近会话、2展示资源。
    readonly property bool recentMode: navigationMode === 1
    readonly property bool resourceMode: navigationMode === 2
    Connections { target: Design.WorkbenchPreferences; function onDeveloperModeChanged() { if (Design.WorkbenchPreferences.developerMode !== 1 && root.resourceMode) root.navigationMode = 0 } }
    readonly property var resources: controller.resourceConversations
    readonly property var rows: {
        if (recentMode) return controller.projects.recentSessions.filter(item => item.title.toLocaleLowerCase().includes(searchInput.text.trim().toLocaleLowerCase()) || item.context.toLocaleLowerCase().includes(searchInput.text.trim().toLocaleLowerCase()))
        const sleeping = new Set(sleepingWorkspaces)
        const source = controller.projects.rows
        const exampleProjects = new Set(source.filter(row => row.sample).map(row => row.project))
        const exampleWorkspaces = new Set(source.filter(row => row.sample).map(row => row.workspace))
        const exampleUnbound = new Set(source.filter(row => row.sample && !row.workspace).map(row => row.project))
        const ordinaryUnbound = new Set(source.filter(row => row.kind === ProjectNavigator.SessionRow && !row.sample && !row.workspace).map(row => row.project))
        for (const row of source) if (exampleProjects.has(row.project) && row.parentGroup) exampleProjects.add(row.parentGroup)
        const all = source.filter(row => resourceMode ? (row.kind === ProjectNavigator.SessionRow ? row.sample : row.sampleGroup || (row.kind === ProjectNavigator.ProjectRow ? exampleProjects.has(row.project) : row.kind === ProjectNavigator.UnboundRow ? exampleUnbound.has(row.project) : exampleWorkspaces.has(row.workspace))) : !row.sample && !row.sampleGroup && (row.kind !== ProjectNavigator.UnboundRow || ordinaryUnbound.has(row.project))).map(row => sleeping.has(row.path)
            ? Object.assign({},row,{title: row.title + " · 有休眠终端"}) : row)
        if (resourceMode && Design.WorkbenchPreferences.developerMode === 1 && resources.length) {
            all.push({kind: ProjectNavigator.ProjectRow, project: "@resources", workspace: "", title: "历史资源"})
            for (const item of resources)
                all.push({kind: ProjectNavigator.SessionRow, project: "@resources", workspace: "", resource: item.id, title: item.title})
        }
        const query = searchInput.text.trim().toLocaleLowerCase()
        const archived = new Set(all.filter(item => item.kind === ProjectNavigator.WorkspaceRow && item.state > 0).map(item => item.workspace))
        const matches = new Set()
        if (query) for (const item of all) {
            if (item.title.toLocaleLowerCase().includes(query)) {
                matches.add(item.project)
                if (item.parentGroup) matches.add(item.parentGroup)
                if (item.workspace) matches.add(item.workspace)
                if (item.parentNavigationKey) matches.add(item.parentNavigationKey)
            }
        }
        return all.filter(item => {
            if (query) return item.title.toLocaleLowerCase().includes(query)
                || (item.kind === ProjectNavigator.ProjectRow && matches.has(item.project))
                || (item.kind === ProjectNavigator.WorkspaceRow && matches.has(item.workspace))
                || (item.kind === ProjectNavigator.UnboundRow && matches.has(item.navigationKey))
            if (!resourceMode && item.kind !== ProjectNavigator.ProjectRow && item.project !== controller.currentProjectId) return false
            if (item.parentGroup && folded[item.parentGroup]) return false
            if (item.parentNavigationKey && folded[item.parentNavigationKey]) return false
            if (archived.has(item.workspace) && item.workspace !== controller.currentWorkspaceId) return false
            if (item.kind !== ProjectNavigator.ProjectRow && folded[item.project]) return false
            return item.kind !== ProjectNavigator.SessionRow || !item.workspace || !folded[item.workspace]
        })
    }
    function toggle(key: string) {
        const next = Object.assign({}, folded)
        next[key] = !next[key]
        folded = next
    }
    function createProject() { createDialog.open() }
    function showSearch() { searchInput.visible = true; searchInput.forceActiveFocus() }
    color: Design.Theme.sidebar
    Design.ProjectGroupDialog { id: importGroup; chat: root.controller }
    Design.ProjectGroupManageDialog { id: groupManager; chat: root.controller }
    Design.FolderWorkspaceDialog { id: groupFolders; chat: root.controller }
    Design.WorkspaceTasksDialog { id: taskLinks; chat: root.controller }
    Design.WorktreeResourcesDialog {
        id: resourcesDialog
        navigator: root.controller.projects
        onOpenHistory: (project, workspace) => {
            if (root.folded[project]) root.toggle(project)
            if (root.folded[workspace]) root.toggle(workspace)
            root.controller.openGroup(project, workspace)
        }
    }
    FolderDialog {
        id: folder
        property string project
        title: "添加本地工作区"
        onAccepted: root.controller.projects.bindWorkspace(project, selectedFolder)
    }
    Design.ProjectTaskDialog { id: taskDialog; navigator: root.controller.projects }
    WorkbenchDialog {
        id: createDialog
        title: Design.UiText.get("新建项目")
        anchors.centerIn: Overlay.overlay
        modal: true; sizeClass: WorkbenchDialog.Compact
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: {
            standardButton(Dialog.Ok).text = "创建"
            standardButton(Dialog.Cancel).text = "取消"
            standardButton(Dialog.Ok).enabled = false
            projectName.clear()
            projectName.forceActiveFocus()
        }
        onAccepted: root.controller.projects.createProject(projectName.text)
        contentItem: DialogInput {
            id: projectName
            Accessible.name: "项目名称"; placeholderText: Design.UiText.get("项目名称"); maximumLength: 120
            onTextChanged: if (createDialog.visible) createDialog.standardButton(Dialog.Ok).enabled = text.trim().length > 0
            onAccepted: if (text.trim()) createDialog.accept()
        }
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10; spacing: 5
        RowLayout {
            Layout.fillWidth: true
            Text { text: Design.UiText.get("项目"); font.pixelSize: 17; font.weight: Font.DemiBold; color: Design.Theme.text; Layout.fillWidth: true }
            Design.IconButton { iconName: "branch"; tooltip: Design.UiText.get("关联任务"); onClicked: taskLinks.present() }
            Design.IconButton { iconName: "plus"; tooltip: Design.UiText.get("新建项目"); enabled: root.controller.projects.writable; onClicked: projectMenu.popup()
                Design.ContextMenu {
                    id: projectMenu
                    Design.ContextMenuItem { text: "新建项目"; onTriggered: createDialog.open() }
                    Design.ContextMenuItem { text: "导入多仓库项目组"; enabled: !!root.controller.projectGroups; onTriggered: importGroup.open() }
                }
            }
            Design.IconButton { iconName: "new"; tooltip: Design.UiText.get("新聊天"); enabled: root.controller.projects.writable; onClicked: root.controller.newSession() }
            Design.IconButton { iconName: "search"; tooltip: "搜索项目与聊天"; onClicked: root.showSearch() }
        }
        TextField {
            id: searchInput
            visible: false; Layout.fillWidth: true
            placeholderText: "搜索项目、工作区或聊天"
            Keys.onEscapePressed: { clear(); visible = false }
        }
        Flow {
            Layout.fillWidth: true
            spacing: 4
            Design.SidebarModeButton { text: Design.UiText.get("项目层级"); checked: root.navigationMode === 0; onClicked: root.navigationMode = 0 }
            Design.SidebarModeButton { text: Design.UiText.get("最近会话"); checked: root.recentMode; onClicked: root.navigationMode = 1 }
            Design.SidebarModeButton { visible: Design.WorkbenchPreferences.developerMode === 1; text: Design.UiText.get("展示资源"); checked: root.resourceMode; onClicked: root.navigationMode = 2 }
        }
        Text { visible: root.navigationMode === 0; Layout.fillWidth: true; text: Design.UiText.get("项目 › 任务／工作树 › 会话"); font.pixelSize: 11; color: Design.Theme.secondary; elide: Text.ElideRight }
        Label { visible: root.recentMode && !root.rows.length; text: Design.UiText.get("暂无最近会话"); color: Design.Theme.secondary }
        ListView {
            id: tree
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true; reuseItems: true; model: root.rows
            property bool pixelWheelEnabled: true
            property bool pixelWheelAnimated: Design.Theme.motionEnabled
            readonly property bool pixelWheelMoving: wheel.kineticRunning
            function pixelScrollBy(x: real, y: real): point { return Qt.point(0, wheel.consumePixels(y)) }
            signal pixelScrollStarted()
            Design.SmoothWheel { id: wheel; view: tree }
            ScrollBar.vertical: ScrollBar { width: 4 }
            delegate: Design.ProjectTreeRow {
                required property var modelData
                entry: modelData; width: tree.width; height: root.recentMode ? 48 : 31
                readonly property string key: entry.navigationKey || entry.workspace || entry.project
                readonly property bool library: entry.project === "@resources"
                writable: !library && root.controller.projects.writable
                collapsed: !!root.folded[key]
                canMove: !root.controller.previewMode && entry.project === root.controller.currentProjectId
                    && entry.workspace !== root.controller.currentWorkspaceId
                selected: root.controller.previewMode ? !!entry.resource && entry.resource === root.controller.currentResourceId
                    : entry.session ? entry.session === root.controller.currentSessionId : !root.controller.currentSessionId && entry.project === root.controller.currentProjectId && (root.controller.currentWorkspaceId ? entry.kind === ProjectNavigator.WorkspaceRow && entry.workspace === root.controller.currentWorkspaceId : entry.kind === ProjectNavigator.ProjectRow)
                onToggled: root.toggle(key)
                onOpened: {
                    if (entry.resource) root.controller.loadResourceConversation(entry.resource)
                    else if (library || entry.kind === ProjectNavigator.UnboundRow) root.toggle(key)
                    else if (entry.session) root.controller.selectSession(entry.session)
                    else {
                        if (collapsed) root.toggle(key)
                        root.controller.openProject(entry.project, entry.workspace)
                    }
                }
                onNewChat: { if (entry.organizationKind === 2 && entry.kind === ProjectNavigator.ProjectRow) { groupFolders.present(entry.project); return }; if (collapsed) root.toggle(key); root.controller.newGroupSession(entry.project, entry.workspace) }
                providers: root.controller.projects.taskProviders
                onResourceRequested: provider => resourcesDialog.showProject(provider, entry.project, entry.workspace)
                onTaskRequested: (provider, title) => {
                    taskDialog.provider = provider
                    taskDialog.title = title
                    taskDialog.project = entry.project
                    taskDialog.initialWorkspace = entry.workspace
                    taskDialog.open()
                }
                onFolderWorkspace: groupFolders.present(entry.project)
                onManageGroup: groupManager.present(entry.project,entry.title)
                onBindFolder: { if (collapsed) root.toggle(key); folder.project = entry.project; folder.open() }
                onMoveHere: { if (collapsed) root.toggle(key); root.controller.moveToGroup(entry.project, entry.workspace) }
            }
        }
    }
}
