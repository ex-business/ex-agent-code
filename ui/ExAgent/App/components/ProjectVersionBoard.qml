pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design
import "ProjectTaskPresentation.js" as Tasks
ColumnLayout {
    id: board
    required property var controller
    property string selectedId: ""
    property int selectedPhase: -1
    property bool showHistory: false
    property var rows: []
    readonly property var selected: rows.find(r => r.id===selectedId) || ({})
    readonly property var phases: ["待启动","需求分析","任务分解","需求与计划评审","开发实现","测试验证","待版本验收","已交付","已阻塞","已暂停","已取消"]
    readonly property var taskStates: ["待启动","排队中","正在启动","执行中","已完成","失败","已取消","结果待核对","已阻塞"]
    readonly property var requirements: Tasks.requirements(controller.teamRuntime?.data || {},controller.currentProjectId)
    readonly property var visibleTasks: (selected.tasks || []).filter(t => (showHistory || t.current===1) && (selectedPhase<0 || t.phase===selectedPhase))
    property var taskIds: []
    onVisibleTasksChanged: {const ids=visibleTasks.map(t => t.id);if(JSON.stringify(ids)!==JSON.stringify(taskIds))taskIds=ids}
    signal requirementRequested(string requirement,int revision)
    signal executionRequested(string workflow,string task)
    signal requirementsRequested()
    spacing: 14
    function refresh() {
        if(!visible || !controller.teamRuntime)return
        // 状态未变化时不替换列表，避免每秒重建卡片和文档焦点。
        const next=controller.teamRuntime.projectVersionBoard(controller.currentProjectId)
        if(JSON.stringify(next)!==JSON.stringify(rows))rows=next
    }
    onVisibleChanged: if(visible)refresh()
    onSelectedIdChanged: {selectedPhase=-1;showHistory=false}
    Connections {target: board.controller;function onWorkspaceChanged(){board.selectedId="";board.refresh()}}
    Connections {target: board.controller.teamRuntime;function onChanged(){board.refresh()}}
    Timer {interval: 1000;repeat: true;running: board.visible;onTriggered: board.refresh()}
    Component.onCompleted: refresh()
    Design.ProjectVersionDialog {id: editor;runtime: board.controller.teamRuntime;project: board.controller.currentProjectId;requirements: board.requirements;onSaved: id => {board.refresh();board.selectedId=id}}
    Design.ProjectNodeDocument {id: document;controller: board.controller}
    Design.WorkbenchConfirmDialog {
        id: deliver
        property var target: ({})
        title: Design.UiText.get("确认版本交付")
        message: Design.UiText.get("仅标记此版本已交付，不提交 Git、不发布文件、不重新执行任务。所有需求必须已通过原流程验收。")
        primaryText: Design.UiText.get("标记已交付")
        onPrimaryRequested: {
            const r=deliver.target
            const result=board.controller.teamRuntime.saveProjectVersion({id:r.id,project:r.project,revision:r.revision,name:r.name,goal:r.goal,state:2,requirements:r.requirements.map(v => ({id:v.id,revision:v.revision}))})
            if(result){close();board.refresh()}else {detail=board.controller.teamRuntime.versionError;detailIsError=true}
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Design.DialogAction {visible: !!board.selected.id;quiet: true;text: Design.UiText.get("版本看板");onClicked: board.selectedId=""}
        Label {Layout.fillWidth: true;text: board.selected.name || Design.UiText.get("版本看板");textFormat: Text.PlainText;color: Design.Theme.text;font.bold: true;font.pixelSize: 17;elide: Text.ElideRight}
        Design.DialogAction {visible: !board.selected.id;primary: true;text: Design.UiText.get("新建版本");enabled: !!board.controller.teamRuntime && board.controller.teamRuntime.writable;onClicked: editor.begin({})}
        Design.DialogAction {visible: !!board.selected.id && board.selected.state===0;text: Design.UiText.get("编辑版本");onClicked: editor.begin(board.selected)}
        Design.DialogAction {visible: !!board.selected.id && board.selected.state===1 && board.selected.canDeliver===1;text: Design.UiText.get("确认版本交付");onClicked: {deliver.target=board.selected;deliver.open()}}
    }
    Label {visible: !board.selected.id;Layout.fillWidth: true;wrapMode: Text.Wrap;text: Design.UiText.get("交付版本关联需求修订，汇总执行与审批；提交版本不会启动任务。");color: Design.Theme.secondary}
    Design.WorkbenchEmptyState {
        visible: !board.rows.length;Layout.fillWidth: true;iconName: "branch"
        heading: Design.UiText.get("为项目创建第一个交付版本")
        description: Design.UiText.get("先建立需求，再把本次交付的需求放入版本；旧需求和任务不会自动迁移。")
        actionText: Design.UiText.get("查看项目需求");onActionRequested: board.requirementsRequested()
    }
    // 看板在宽屏横向分列，窄屏自然折行，不强制横向拖动八列。
    GridLayout {
        visible: !board.selected.id && board.rows.length>0
        Layout.fillWidth: true;columns: board.width<760?1:board.width<1100?2:3;columnSpacing: 12;rowSpacing: 12
        Repeater {
            model: board.phases
            delegate: Rectangle {
                id: lane
                required property int index
                required property string modelData
                readonly property var versions: board.rows.filter(r => r.phase===index)
                property var versionIds: []
                onVersionsChanged: {const ids=versions.map(r => r.id);if(JSON.stringify(ids)!==JSON.stringify(versionIds))versionIds=ids}
                visible: versions.length>0
                Layout.fillWidth: true;Layout.alignment: Qt.AlignTop
                implicitHeight: contents.implicitHeight+24;radius: Design.Theme.controlRadius;color: Design.Theme.surface;border.color: Design.Theme.border
                ColumnLayout {
                    id: contents;x:12;y:12;width:parent.width-24;spacing:10
                    Label {text: Design.UiText.get(lane.modelData)+" · "+lane.versions.length;color: Design.Theme.secondary;font.bold:true}
                    Repeater {
                        model: lane.versionIds
                        delegate: Design.ProjectEntryCard {
                            required property string modelData
                            readonly property var record: board.rows.find(r => r.id===modelData) || ({})
                            Layout.fillWidth:true;title: record.name;iconName: record.running>0?"terminal":"branch"
                            detail: Design.UiText.format("需求 %1 · 运行 %2 · 完成 %3/%4",[(record.requirements || []).length,record.running,record.complete,record.total])
                            Accessible.description: badge
                            badge: record.approvals>0?Design.UiText.format("待审批 %1",[record.approvals]):record.failed>0?Design.UiText.format("异常 %1",[record.failed]):""
                            onClicked: board.selectedId=record.id
                        }
                    }
                }
                Behavior on opacity {NumberAnimation {duration: Design.Theme.pressDuration}}
            }
        }
    }
    ColumnLayout {
        visible: !!board.selected.id;Layout.fillWidth:true;spacing:14
        Label {Layout.fillWidth:true;wrapMode:Text.Wrap;textFormat:Text.PlainText;text:board.selected.goal || "";color:Design.Theme.secondary}
        Label {Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.get(board.phases[board.selected.phase || 0])+" · "+Design.UiText.format("需求 %1 · 运行 %2 · 完成 %3/%4",[(board.selected.requirements || []).length,board.selected.running || 0,board.selected.complete || 0,board.selected.total || 0]);color:Design.Theme.text;font.bold:true}
        Label {visible: (board.selected.missingFlows || 0)>0;Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.get("部分需求尚未配置流程，请进入对应需求配置；看板不会自动派发。");color:Design.Theme.warning}
        Label {visible: (board.selected.approvals || 0)>0;Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.format("待审批 %1",[board.selected.approvals || 0])+" · "+Design.UiText.get("请查看下方审批任务，进入原执行页核对后处理。");color:Design.Theme.warning;font.bold:true}
        Repeater {
            model: board.selected.gates || []
            delegate: Design.DialogAction {
                required property var modelData
                text: Design.UiText.get(modelData.title); onClicked: board.requirementRequested(modelData.requirement,modelData.revision)
            }
        }
        Flow {
            Layout.fillWidth:true;spacing:8
            Repeater {
                model: board.phases.slice(0,8)
                delegate: Design.DialogAction {
                    id: phaseAction
                    required property int index
                    required property string modelData
                    readonly property var stage:(board.selected.stages || [])[index] || ({})
                    text: Design.UiText.get(modelData)+(stage.total?" · "+stage.complete+"/"+stage.total:"")+(stage.running?" · "+Design.UiText.format("运行 %1",[stage.running]):"")+(stage.waiting?" · "+Design.UiText.format("待审批 %1",[stage.waiting]):"")
                    primary: board.selectedPhase===index;quiet: board.selectedPhase!==index
                    onClicked: board.selectedPhase=board.selectedPhase===index?-1:index
                    Rectangle {
                        id: activityDot
                        width: 5; height: 5; radius: 2.5; anchors.right: parent.right; anchors.bottom: parent.bottom
                        visible: phaseAction.stage.running>0; color: Design.Theme.accent
                        SequentialAnimation on opacity {
                            running: activityDot.visible && Design.Theme.motionEnabled; loops: Animation.Infinite
                            NumberAnimation {from: 0.35;to: 1;duration: 650}
                            NumberAnimation {from: 1;to: 0.35;duration: 650}
                        }
                    }
                    Behavior on opacity {NumberAnimation {duration:Design.Theme.pressDuration}}
                }
            }
        }
        RowLayout {
            Layout.fillWidth:true
            Label {Layout.fillWidth:true;text:Design.UiText.get(board.selectedPhase<0?"节点任务":"节点任务")+(board.selectedPhase>=0?" · "+Design.UiText.get(board.phases[board.selectedPhase]):"");color:Design.Theme.text;font.bold:true}
            Design.DialogAction {quiet:true;text:Design.UiText.get(board.showHistory?"仅当前执行":"查看执行历史");onClicked:board.showHistory=!board.showHistory}
        }
        Repeater {
            model:board.taskIds
            delegate: Rectangle {
                id: taskCard
                required property string modelData
                readonly property var record: board.visibleTasks.find(t => t.id===modelData) || ({})
                Layout.fillWidth:true;implicitHeight:taskBody.implicitHeight+24;color:Design.Theme.surface;border.color:taskCard.record.approval?Design.Theme.warning:Design.Theme.border;radius:Design.Theme.controlRadius
                ColumnLayout {
                    id:taskBody;x:12;y:12;width:parent.width-24;spacing:8
                    Label {Layout.fillWidth:true;wrapMode:Text.Wrap;textFormat:Text.PlainText;text:taskCard.record.title;color:Design.Theme.text;font.bold:true}
                    Label {Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.get(board.phases[taskCard.record.phase])+" · "+Design.UiText.get(board.taskStates[taskCard.record.state])+" · "+(taskCard.record.role || taskCard.record.adapter || "")+" · "+(taskCard.record.model || "");color:Design.Theme.secondary}
                    Label {visible:!!taskCard.record.wait;Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.get(taskCard.record.wait);color:taskCard.record.approval?Design.Theme.warning:Design.Theme.secondary}
                    Flow {
                        Layout.fillWidth:true;spacing:8
                        Design.DialogAction {text:Design.UiText.get(taskCard.record.approval?"查看待审批执行":"查看执行");onClicked:board.executionRequested(taskCard.record.workflow,taskCard.record.id)}
                        Design.DialogAction {visible:taskCard.record.document===1;text:Design.UiText.get("阅读节点文档");onClicked:document.present(board.selectedId,taskCard.record.id)}
                    }
                }
            }
        }
        Label {visible:!(board.selected.tasks || []).length;Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.get("尚无执行任务，进入需求配置并启动流程后在这里查看。");color:Design.Theme.secondary}
        Label {text:Design.UiText.get("版本需求");color:Design.Theme.text;font.bold:true}
        Repeater {
            model:board.selected.requirements || []
            delegate: Design.ProjectEntryCard {
                required property var modelData
                Layout.fillWidth:true;title:modelData.name;iconName:"file"
                detail:"r"+modelData.revision+" · "+Design.UiText.get(board.phases[modelData.phase || 0])+(modelData.detail?" · "+Design.UiText.error(modelData.detail):"")
                onClicked:board.requirementRequested(modelData.id,modelData.revision)
            }
        }
        Label {Layout.fillWidth:true;elide:Text.ElideRight;text:Design.UiText.get("最近更新")+" · "+(board.selected.activityAt || "");color:Design.Theme.muted;font.pixelSize:12}
    }
    Label {visible:!!board.controller.teamRuntime?.versionError;Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.error(board.controller.teamRuntime?.versionError || "");color:Design.Theme.warning}
}
