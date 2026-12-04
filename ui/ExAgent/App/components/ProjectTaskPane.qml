pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design
import "ProjectTaskPresentation.js" as Tasks
import "TeamWorkflowPresentation.js" as Presentation

ColumnLayout {
    id: pane
    required property var controller
    required property var configuration
    property string selectedWorkflow: ""
    property string selectedStep: ""
    property string failure: ""
    property string cancellingWorkflow: ""
    property int limit: 20
    property bool showHistory: false
    signal configureRequested()
    readonly property var runtime: controller.teamRuntime
    readonly property var runtimeData: runtime ? runtime.data : ({})
    readonly property var groups: Tasks.build(runtimeData, configuration, controller.currentProjectId)
    readonly property var visibleGroups: groups.filter(g => showHistory || !Tasks.historical(g))
    readonly property var selected: groups.find(g => g.id === selectedWorkflow) || ({})
    readonly property var step: (selected.tasks || []).find(t => t.id === selectedStep) || ({})
    readonly property var summary: { const revision = runtimeData.revision; return runtime && selected.id ? runtime.workflowDetails(selected.id) : ({}) }
    readonly property var choices: Tasks.choices(runtimeData, configuration, controller.currentProjectId, controller.projects.rows)
    onGroupsChanged: if (selectedWorkflow && !groups.some(g => g.id === selectedWorkflow)) { selectedWorkflow = ""; selectedStep = "" }
    function inspect(id) { selectedWorkflow = id; selectedStep = "" }
    function act(operation, workflow) { if (!runtime.workflowAction(workflow || selected.id, operation)) failure = runtime.error; else failure = "" }
    spacing: 12
    Design.ProjectTaskComposer { id: composer; runtime: pane.runtime; choices: pane.choices; onSaved: workflow => pane.inspect(workflow) }
    Design.TeamWorkflowDetails { id: details; runtime: pane.runtime }
    Design.TeamReviewFeedback { id: feedback; runtime: pane.runtime }
    Design.WorkbenchConfirmDialog {
        id: cancelTask
        title: Design.UiText.get("取消项目任务")
        message: Design.UiText.get("停止未开始的阶段，并请求停止正在执行的阶段。保留会话与结果，不撤销文件修改。")
        primaryText: Design.UiText.get("取消任务"); destructive: true
        onPrimaryRequested: { pane.act(3, pane.cancellingWorkflow); if (!pane.failure) close(); else { detail = pane.failure; detailIsError = true } }
    }
    RowLayout {
        Layout.fillWidth: true
        Label { text: Design.UiText.get("项目任务"); color: Design.Theme.text; font.pixelSize: 15; font.bold: true; Layout.fillWidth: true }
        Design.DialogAction { text: Design.UiText.get("新建任务"); primary: true; enabled: !!pane.runtime && pane.runtime.writable; onClicked: composer.begin() }
    }
    Design.WorkbenchEmptyState {
        visible: !pane.groups.length; Layout.fillWidth: true; iconName: "branch"
        heading: Design.UiText.get("从一个任务开始")
        description: Design.UiText.get("填写目标，选择四个角色的独立会话，预览后保存任务。确认执行后才会调用模型。")
        actionText: Design.UiText.get("配置团队与角色"); onActionRequested: pane.configureRequested()
    }
    Repeater {
        model: pane.selected.id ? [] : pane.visibleGroups.slice(0, pane.limit)
        delegate: Design.ProjectEntryCard {
            required property var modelData
            Layout.fillWidth: true; title: modelData.title; iconName: "branch"
            detail: Design.UiText.get("已完成") + " " + modelData.complete + " / " + modelData.tasks.length
            badge: modelData.id.slice(0,8); checked: pane.selectedWorkflow === modelData.id
            onClicked: pane.inspect(modelData.id)
        }
    }
    Flow {
        Layout.fillWidth: true; spacing: 6
        Design.DialogAction { visible: !!pane.selected.id; quiet: true; text: Design.UiText.get("返回任务列表"); onClicked: { pane.selectedWorkflow = ""; pane.selectedStep = "" } }
        Design.DialogAction { visible: !pane.selected.id && pane.visibleGroups.length > pane.limit; text: Design.UiText.get("显示更多任务"); onClicked: pane.limit += 20 }
        Design.DialogAction { visible: pane.visibleGroups.length < pane.groups.length || pane.showHistory; quiet: true; text: Design.UiText.get(pane.showHistory ? "收起历史批次" : "历史与返工批次"); onClicked: pane.showHistory = !pane.showHistory }
    }
    ColumnLayout {
        visible: !!pane.selected.id; Layout.fillWidth: true; spacing: 10
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: pane.selected.title || ""; font.bold: true; color: Design.Theme.text }
        Label { text: Design.UiText.get(Presentation.state(pane.summary.state)); color: Design.Theme.secondary }
        Flow {
            Layout.fillWidth: true; spacing: 6
            Repeater {
                model: pane.selected.tasks || []
                delegate: Design.DialogAction {
                    required property var modelData
                    text: modelData.role + " · " + Design.UiText.get(Presentation.taskState(modelData.state))
                    width: Math.min(implicitWidth, pane.width); clip: true
                    ToolTip.visible: hovered; ToolTip.text: text
                    primary: pane.selectedStep === modelData.id
                    Accessible.name: Design.UiText.get("查看阶段") + " · " + modelData.role
                    onClicked: pane.selectedStep = modelData.id
                }
            }
        }
        Flow {
            Layout.fillWidth: true; spacing: 6
            Design.DialogAction { visible: !!pane.selected.logicalId && pane.summary.manageable !== 1 && pane.summary.uncertain === 0; text: Design.UiText.get("重试此任务"); enabled: !!pane.runtime && pane.runtime.writable; onClicked: composer.retry(pane.selected) }
            Design.DialogAction { visible: pane.summary.pending === pane.summary.total && pane.summary.total > 0 && pane.summary.control === 0; text: Design.UiText.get("开始任务"); primary: true; enabled: !!pane.runtime && pane.runtime.writable; onClicked: { if (!pane.runtime.approvePlan(pane.selected.id)) pane.failure = pane.runtime.error; else pane.failure = "" } }
            Design.DialogAction { visible: pane.summary.manageable === 1 && pane.summary.control === 0; text: Design.UiText.get("暂停任务"); onClicked: pane.act(1) }
            Design.DialogAction { visible: pane.summary.control === 1; text: Design.UiText.get("恢复任务"); onClicked: pane.act(2) }
            Design.DialogAction { visible: pane.summary.manageable === 1 && pane.summary.control !== 2; text: Design.UiText.get("取消任务"); onClicked: { pane.cancellingWorkflow = pane.selected.id; cancelTask.open() } }
            Design.DialogAction { text: Design.UiText.get("成果与执行详情"); onClicked: details.show(pane.selected.id) }
        }
        Design.ProjectTaskHistory { Layout.fillWidth: true; record: pane.selected; runtime: pane.runtime; onInspectRequested: workflow => details.show(workflow) }
        Label { visible: !!pane.step.id; Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: [pane.step.role, pane.step.model].filter(Boolean).join(" · "); color: Design.Theme.secondary }
        Flow {
            visible: !!pane.step.id; Layout.fillWidth: true; spacing: 6
            Design.DialogAction { text: Design.UiText.get("打开角色会话"); enabled: !!pane.step.session; onClicked: pane.controller.selectSession(pane.step.session) }
            Design.DialogAction { text: Design.UiText.get("审查通过"); visible: pane.step.kind === 2 && pane.step.state === 4 && pane.step.reviewDecision === 0; enabled: !!pane.runtime && pane.runtime.writable; onClicked: { if (!pane.runtime.action(pane.step.id, 6)) pane.failure = pane.runtime.error } }
            Design.DialogAction { text: Design.UiText.get("要求返工"); visible: pane.step.kind === 2 && pane.step.state === 4 && pane.step.reviewDecision === 0; enabled: !!pane.runtime && pane.runtime.writable; onClicked: feedback.review(pane.step.id) }
        }
        ScrollView {
            visible: !!pane.step.id; Layout.fillWidth: true; Layout.preferredHeight: 240; clip: true; contentWidth: availableWidth
            TextArea { readOnly: true; selectByMouse: true; wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText; text: pane.step.result || Design.UiText.get("暂无任务结果"); color: Design.Theme.text; background: Rectangle { color: Design.Theme.surface; radius: Design.Theme.controlRadius } }
        }
    }
    Label { visible: !!pane.failure; text: Design.UiText.error(pane.failure); textFormat: Text.PlainText; wrapMode: Text.Wrap; Layout.fillWidth: true; color: Design.Theme.warning }
}
