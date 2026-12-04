pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design
ColumnLayout {
    id: pane
    required property var runtime
    required property var bindings
    required property var choices
    property string planJson: ""
    property string validatedJson: ""
    property string validatedGoal: ""
    property var preview: ({})
    property string planningTask: ""
    property bool advanced: false
    property string actionError: ""
    readonly property var snapshot: runtime ? runtime.data : ({})
    readonly property var batches: { const revision = snapshot.revision; return runtime ? runtime.workflows() : [] }
    readonly property var completedPlans: (snapshot.tasks || []).filter(t => t.state===4 && t.purpose===1).map(t => ({id:t.id,name:t.title}))
    readonly property bool reviewed: !!preview.id && validatedJson===planJson && validatedGoal===goal.text
    spacing: 10
    function check() {
        preview=runtime.previewPlan(goal.text,planJson)
        validatedJson=planJson;validatedGoal=goal.text
        actionError=preview.id?"":runtime.error
    }
    function importResult(id) { const task=(snapshot.tasks || []).find(t => t.id===id);if(task)planJson=task.result }
    Label { Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.get("填写总目标，由只读任职起草计划。计划先预览并保存为待确认任务；统一确认后才排队，审查通过仍需单独决定。");color:Design.Theme.secondary }
    Design.DialogTextArea { id:goal;Layout.fillWidth:true;Layout.preferredHeight:100;placeholderText:Design.UiText.get("总目标与验收要求");Accessible.name:placeholderText }
    Design.DialogSelect { id:planner;Layout.fillWidth:true;model:pane.choices;textRole:"name";valueRole:"id";Accessible.name:Design.UiText.get("规划任职") }
    Flow { Layout.fillWidth:true;spacing:6
        Design.DialogAction { text:Design.UiText.get("创建只读规划任务");enabled:pane.runtime && pane.runtime.writable && !!goal.text.trim()
            onClicked:{pane.planningTask=pane.runtime.requestPlan(planner.currentValue || "",goal.text);pane.actionError=pane.planningTask?"":pane.runtime.error} }
        Design.DialogAction { text:Design.UiText.get("确认执行规划");visible:!!pane.planningTask;enabled:((pane.snapshot.tasks || []).find(t => t.id===pane.planningTask) || {}).state===0
            onClicked:pane.actionError=pane.runtime.action(pane.planningTask,1)?"":pane.runtime.error }
        Design.DialogAction { text:Design.UiText.get("使用计划模板");onClicked:{pane.planJson=pane.runtime.planTemplate();pane.advanced=true} }
    }
    Label { visible:!!pane.planningTask;Layout.fillWidth:true;wrapMode:Text.Wrap;color:Design.Theme.secondary;text:Design.UiText.get("规划任务保存在团队任务中，可查看会话、停止及处理审批；完成后从下方导入结果。") }
    RowLayout { Layout.fillWidth:true;visible:pane.completedPlans.length>0
        Design.DialogSelect { id:completed;Layout.fillWidth:true;model:pane.completedPlans;textRole:"name";valueRole:"id";Accessible.name:Design.UiText.get("已完成的规划") }
        Design.DialogAction { text:Design.UiText.get("导入规划结果");onClicked:pane.importResult(completed.currentValue || "") }
    }
    Design.DialogAction { text:Design.UiText.get(pane.advanced?"收起计划数据":"编辑计划数据");onClicked:pane.advanced=!pane.advanced }
    Design.DialogTextArea { visible:pane.advanced;Layout.fillWidth:true;Layout.preferredHeight:visible?180:0;text:pane.planJson;Accessible.name:Design.UiText.get("计划 JSON");onTextChanged:if(text!==pane.planJson)pane.planJson=text }
    Flow { Layout.fillWidth:true;spacing:6
        Design.DialogAction { text:Design.UiText.get("校验并预览计划");enabled:!!pane.planJson && !!goal.text.trim();onClicked:pane.check() }
        Design.DialogAction { text:Design.UiText.get("保存待确认批次");primary:true;enabled:pane.runtime && pane.runtime.writable && pane.reviewed
            onClicked:{const id=pane.runtime.createPlan(goal.text,pane.planJson);pane.actionError=id?"":pane.runtime.error;if(id){pane.preview=({});pane.planJson=""}} }
    }
    Repeater { model:pane.reviewed?(pane.preview.tasks || []):[]
        delegate:ColumnLayout { id:step;required property var modelData;Layout.fillWidth:true;spacing:4
            Label { Layout.fillWidth:true;textFormat:Text.PlainText;wrapMode:Text.Wrap;text:step.modelData.title;color:Design.Theme.text;font.bold:true }
            Label { Layout.fillWidth:true;textFormat:Text.PlainText;wrapMode:Text.Wrap;text:((pane.choices.find(b => b.id===step.modelData.binding) || {}).name || step.modelData.binding)+" · "+Design.UiText.get(["","工作任务","独立审查","集成任务"][step.modelData.kind])+" · "+Design.UiText.get("前置任务")+" "+(step.modelData.dependencies.map(id => (pane.preview.tasks.find(t => t.id===id) || {}).title || id).join("、") || Design.UiText.get("无"))+" · "+step.modelData.executionSnapshot.adapter+" / "+step.modelData.executionSnapshot.model;color:Design.Theme.secondary }
            Label { Layout.fillWidth:true;textFormat:Text.PlainText;wrapMode:Text.Wrap;text:step.modelData.prompt;color:Design.Theme.secondary }
        }
    }
    Label { visible:!!pane.actionError || (!!pane.runtime && !!pane.runtime.error);Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.get(pane.actionError || (pane.runtime?pane.runtime.error:""));color:Design.Theme.warning }
    Design.TeamReplanControls { Layout.fillWidth:true;runtime:pane.runtime;choices:pane.choices;batches:pane.batches }
    Label { text:Design.UiText.get("执行批次");font.bold:true;color:Design.Theme.text }
    ListView { Layout.fillWidth:true;Layout.preferredHeight:Math.min(contentHeight,260);clip:true;reuseItems:true;spacing:10;model:pane.batches
        delegate:ColumnLayout { id:batch;required property var modelData;width:ListView.view.width;spacing:5
            Label { Layout.fillWidth:true;textFormat:Text.PlainText;wrapMode:Text.Wrap;text:batch.modelData.title+" · "+Design.UiText.get(["待确认","执行中","等待审查决定","全部完成","存在失败、取消或审查返工","已取消","待核对"][batch.modelData.state]);color:Design.Theme.text }
            Label { Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.get("已完成")+" "+batch.modelData.complete+" / "+batch.modelData.total+" · "+Design.UiText.get("等待审查决定")+" "+batch.modelData.review+" · "+Design.UiText.get("审查返工")+" "+batch.modelData.rework;color:Design.Theme.secondary }
            Design.DialogAction { visible:batch.modelData.pending===batch.modelData.total;text:Design.UiText.get("确认整个批次");Accessible.name:text+" · "+batch.modelData.id.slice(0,8);primary:true;enabled:pane.runtime && pane.runtime.writable;onClicked:pane.actionError=pane.runtime.approvePlan(batch.modelData.id)?"":pane.runtime.error }
        }
    }
}
