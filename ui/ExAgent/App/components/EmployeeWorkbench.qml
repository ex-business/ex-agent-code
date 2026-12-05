pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.Chat
import ExAgent.App as Design
Control {
    id:root
    required property ChatController controller
    signal configurationRequested(string team)
    signal executionRequested()
    signal agentsRequested(var anchor)
    signal botsRequested()
    signal supervisionRequested()
    signal projectRequested(string project)
    signal projectTaskRequested(string project,string workflow,string task)
    property string memberId:""
    property string projectId:""
    property string teamId:""
    property string taskId:""
    property string pinnedTask:""
    property var employees:[]
    property var tasks:[]
    property var details:({})
    property string cursor:""
    property bool historyPaged:false
    property string historyScope:""
    property string failure:""
    property int section:0
    property int visitedMask:0
    onSectionChanged:if(visible)visitedMask|=1<<section
    property bool membersOpen:false
    readonly property var employee:employees.find(e=>e.id===memberId) || ({})
    readonly property var record:details.task || ({})
    readonly property var projects:controller.projects.rows.filter(p=>p.kind===ProjectNavigator.ProjectRow && p.project!=="inbox")
    readonly property var projectOptions:[{project:"",title:Design.UiText.get("全部项目")}].concat(projects)
    readonly property var teamOptions:[{id:"",name:Design.UiText.get("全部团队")}].concat(directory.data.teams || [])
    readonly property var filteredEmployees:employees.filter(e=>(e.name+" "+e.position+" "+e.teamName).toLowerCase().includes(search.text.trim().toLowerCase()))
    TeamDirectory {id:directory;projects:root.controller.projects}
    function begin(projectOnly){projectId=projectOnly?controller.currentProjectId:"";refresh()}
    function filterTeam(team){teamId=team;refresh()}
    function openEmployee(member,project,task){projectId=project || "";teamId="";pinnedTask=task || "";memberId=member;refresh();loadTasks()}
    function refresh(){
        if(!visible)return
        directory.reload()
        const next=controller.teamRuntime.employeeOverview(projectId,teamId)
        if(JSON.stringify(next)!==JSON.stringify(employees))employees=next
        if(!employees.some(e=>e.id===memberId))memberId=employees.find(e=>e.active>0)?.id || employees[0]?.id || ""
        if(memberId)loadTasks();else{tasks=[];details=({});taskId=""}
    }
    function loadTasks(){
        if(!visible || !memberId)return
        const response=controller.teamRuntime.employeeTasks(memberId,projectId,"")
        if(response.error){failure=response.error;return}
        const key=memberId+":"+projectId,fresh=response.items || []
        if(key!==historyScope){tasks=fresh;cursor=response.next || "";historyPaged=false;historyScope=key}
        else {const merged=new Map(tasks.map(t=>[t.id,t]));for(const t of fresh)merged.set(t.id,t);const next=Array.from(merged.values()).sort((a,b)=>b.createdAt.localeCompare(a.createdAt) || b.id.localeCompare(a.id));if(JSON.stringify(tasks)!==JSON.stringify(next))tasks=next;if(!historyPaged)cursor=response.next || ""}
        failure=""
        if(response.current?.id && !tasks.some(t=>t.id===response.current.id))tasks=[response.current].concat(tasks)
        if(pinnedTask && !tasks.some(t=>t.id===pinnedTask)) {const linked=controller.teamRuntime.employeeTaskDetails(memberId,pinnedTask,"");if(linked.error || projectId && linked.task?.project!==projectId){failure=linked.error || Design.UiText.get("任务不属于当前项目");pinnedTask="";return}tasks=[linked.task].concat(tasks)}
        const preferred=pinnedTask && tasks.some(t=>t.id===pinnedTask)?pinnedTask:"";pinnedTask=""
        if(preferred)taskId=preferred
        else if(!tasks.some(t=>t.id===taskId))taskId=response.current?.id || tasks[0]?.id || ""
        readDetails()
    }
    function readDetails(){if(!visible || !memberId || !taskId){details=({});return}const next=controller.teamRuntime.employeeTaskDetails(memberId,taskId,"");if(JSON.stringify(next)!==JSON.stringify(details))details=next}
    function more(){const response=controller.teamRuntime.employeeTasks(memberId,projectId,cursor);if(response.error){failure=response.error;return}const merged=new Map(tasks.map(t=>[t.id,t]));for(const t of response.items || [])merged.set(t.id,t);tasks=Array.from(merged.values()).sort((a,b)=>b.createdAt.localeCompare(a.createdAt) || b.id.localeCompare(a.id));cursor=response.next || "";historyPaged=true}
    onMemberIdChanged:{taskId="";tasks=[];historyScope="";details=({});section=0;membersOpen=false;Qt.callLater(loadTasks)}
    onProjectIdChanged:{taskId="";tasks=[];historyScope="";Qt.callLater(refresh)}
    onTeamIdChanged:Qt.callLater(refresh)
    onTaskIdChanged:{section=0;visitedMask=visible?1:0;details=({});Qt.callLater(readDetails)}
    onVisibleChanged:if(visible){visitedMask|=1<<section;Qt.callLater(refresh)}
    Connections {target:root.controller.teamRuntime;function onChanged(){if(root.visible)Qt.callLater(root.refresh)}}
    Timer {interval:2000;repeat:true;running:root.visible && [1,2,3].includes(root.record.state);onTriggered:root.readDetails()}
    ColumnLayout {
        anchors.fill:parent;anchors.margins:12;spacing:8
        Label {visible:!!root.failure || !!directory.error;Layout.fillWidth:true;text:Design.UiText.error(root.failure || directory.error);color:Design.Theme.warning;wrapMode:Text.Wrap}
        RowLayout {
            Layout.fillWidth:true;Layout.fillHeight:true;spacing:12
            ColumnLayout {
                visible:root.width>=900 || root.membersOpen;Layout.preferredWidth:210;Layout.fillWidth:root.width<900;Layout.fillHeight:true;spacing:12
                Design.DialogAction {visible:root.width<900;quiet:true;text:Design.UiText.get("返回员工工作台");onClicked:root.membersOpen=false}
                Design.DialogSelect {Layout.fillWidth:true;model:root.teamOptions;textRole:"name";valueRole:"id";currentIndex:root.teamOptions.findIndex(t=>t.id===root.teamId);Accessible.name:Design.UiText.get("筛选团队");onActivated:index=>root.teamId=root.teamOptions[index].id}
                Label {text:Design.UiText.get("数字员工");color:Design.Theme.secondary;font.pixelSize:12;Layout.topMargin:8}
                Design.DialogInput {id:search;visible:root.employees.length>8;Layout.fillWidth:true;placeholderText:Design.UiText.get("搜索数字员工")}
                Design.EmployeeList {Layout.fillWidth:true;Layout.fillHeight:true;employees:root.filteredEmployees;selectedId:root.memberId;onSelected:member=>root.memberId=member}
                Design.DialogAction {text:Design.UiText.get("管理团队");quiet:true;onClicked:root.configurationRequested(root.teamId)}
            }
            Rectangle {visible:root.width>=900;Layout.fillHeight:true;implicitWidth:1;color:Design.Theme.border}
            ColumnLayout {
                visible:root.width>=900 || !root.membersOpen;Layout.fillWidth:true;Layout.fillHeight:true;spacing:8
                Design.DialogAction {visible:root.width<900;quiet:true;text:Design.UiText.get(root.membersOpen?"收起员工列表":"选择数字员工");onClicked:root.membersOpen=!root.membersOpen}
                Design.WorkbenchEmptyState {visible:!root.employee.id;Layout.fillWidth:true;heading:Design.UiText.get("还没有数字员工");description:Design.UiText.get("创建团队成员后，在这里查看他的工作。");actionText:Design.UiText.get("管理团队");onActionRequested:root.configurationRequested(root.teamId)}
                RowLayout {
                    visible:!!root.employee.id;Layout.fillWidth:true
                    Label {text:root.employee.name || "";font.pixelSize:16;font.weight:Font.DemiBold;color:Design.Theme.text}
                    Repeater {model:[{label:"工作",page:0},{label:"成果",page:2}]
                        delegate:Design.DialogAction {required property var modelData;quiet:true;text:Design.UiText.get(modelData.label);font.weight:root.section===modelData.page?Font.DemiBold:Font.Normal;onClicked:root.section=modelData.page
                            Rectangle {anchors.bottom:parent.bottom;anchors.horizontalCenter:parent.horizontalCenter;width:parent.width-20;height:2;color:Design.Theme.text;visible:root.section===parent.modelData.page}
                        }
                    }
                    Item {Layout.fillWidth:true}
                    Design.DialogAction {id:moreButton;text:"…";quiet:true;Accessible.name:Design.UiText.get("更多操作");onClicked:employeeMenu.popup(moreButton,0,moreButton.height)}
                    Design.DialogAction {visible:!!root.record.id;text:Design.UiText.get("项目看板");quiet:true;onClicked:root.projectTaskRequested(root.record.project,root.record.workflow,root.record.id)}
                }
                Design.DialogSelect {visible:!!root.employee.id && root.tasks.length>0;Layout.fillWidth:true;model:root.tasks;textRole:"title";valueRole:"id";currentIndex:root.tasks.findIndex(t=>t.id===root.taskId);Accessible.name:Design.UiText.get("员工任务");onActivated:index=>{root.taskId=root.tasks[index].id;root.section=0}}
                Rectangle {Layout.fillWidth:true;implicitHeight:1;color:Design.Theme.border}
                Label {visible:!!root.employee.id && !root.tasks.length;Layout.fillWidth:true;text:Design.UiText.get("暂无工作记录");color:Design.Theme.secondary}
                Label {visible:!!root.record.id && root.section===0;Layout.fillWidth:true;text:(root.record.state>=4?Design.UiText.get("最近工作")+" · ":"")+Design.UiText.get(root.record.rework===1?"需返工":["待开始","排队中","正在启动","执行中","已完成","失败","已取消","结果待核对","已阻塞"][root.record.state] || "");color:[5,7,8].includes(root.record.state)?Design.Theme.danger:Design.Theme.secondary}
                Item {
                    Layout.fillWidth:true;Layout.fillHeight:true
                    Loader {
                        anchors.fill:parent;asynchronous:true;active:(root.visitedMask&1)!==0;visible:root.section===0 && !!root.record.id
                        sourceComponent:Component {Design.NodeDiscussionPane {controller:root.controller;memberId:root.memberId;taskId:root.taskId;details:root.details;section:2;compact:true;onExecutionRequested:{if(root.details.session)root.controller.selectSession(root.details.session)}}}
                    }
                    Loader {
                        anchors.fill:parent;asynchronous:true;active:(root.visitedMask&2)!==0;visible:root.section===1
                        sourceComponent:Component {Design.EmployeeTaskHistory {records:root.tasks;projects:root.projects;selectedId:root.taskId;hasMore:!!root.cursor;onSelected:task=>{root.taskId=task;root.section=0};onMoreRequested:root.more()}}
                    }
                    Loader {
                        anchors.fill:parent;asynchronous:true;active:(root.visitedMask&4)!==0;visible:root.section===2
                        sourceComponent:Component {Design.NodeFilesPane {controller:root.controller;taskId:root.taskId;files:root.section===2?root.details.files || []:[]}}
                    }
                }
            }
        }
    }
    Design.ContextMenu {
        id:employeeMenu
        Design.ContextMenuItem {text:Design.UiText.get("工作历史");onTriggered:root.section=1}
        Design.ContextMenuItem {text:Design.UiText.get("阅读成果");enabled:!!root.details.document?.id;onTriggered:documentView.open()}
        Design.ContextMenuItem {text:Design.UiText.get("完整会话");enabled:!!root.details.session;onTriggered:{root.controller.selectSession(root.details.session);root.projectRequested(root.record.project)}}
    }
    Design.WorkbenchDialog {
        id:documentView;title:root.details.document?.title || Design.UiText.get("节点文档");sizeClass:Design.WorkbenchDialog.Tool;anchors.centerIn:Overlay.overlay
        contentItem:ScrollView {id:documentScroll;contentWidth:availableWidth;clip:true;Design.ProjectTaskResult {width:documentScroll.availableWidth;controller:root.controller;identity:root.taskId+":"+(root.details.document?.digest || "");source:root.details.document?.source || ""}}
        footer:Design.WorkbenchDialogActions {primaryText:Design.UiText.get("完成");onPrimaryRequested:documentView.close();onCancelled:documentView.close()}
    }
}
