pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design
ColumnLayout {
    id:root
    required property var controller
    property var details:({})
    // 员工工作区采用紧凑对话样式，项目节点保留原有详情布局。
    property bool compact:false
    property var rows:[]
    property var messageIds:[]
    property var opened:({})
    function syncIds(){const next=rows.filter(row=>section===2 || (section===0?(row.role===1 || row.role===2):(row.role===3 || row.role===4))).map(row=>row.id);if(JSON.stringify(messageIds)!==JSON.stringify(next))messageIds=next}
    onRowsChanged:syncIds()
    onSectionChanged:syncIds()
    function toggle(id){const next=Object.assign({},opened);next[id]=!next[id];opened=next}
    property string cursor:""
    property string loadedRun:""
    property bool paged:false
    property string tailAfter:""
    property int section:0
    property string failure:""
    property string taskId:""
    property string releaseId:""
    property string memberId:""
    function readPage(after){return memberId?controller.teamRuntime.employeeTaskDetails(memberId,taskId,after):controller.teamRuntime.projectNodeDetails(releaseId,taskId,after)}
    signal executionRequested()
    function reload(){
        if(details.task?.id!==taskId)return
        const key=taskId+":"+(details.conversation?.run || ""),fresh=details.conversation?.items || []
        if(key!==loadedRun){loadedRun=key;rows=fresh;cursor=details.conversation?.next || "";paged=false;tailAfter=""}
        else {
            // 流式更新只替换已知消息，不丢弃用户已加载的后续页。
            const merged=new Map(rows.map(row=>[row.id,row]));for(const row of fresh)merged.set(row.id,row)
            rows=Array.from(merged.values()).sort((a,b)=>a.position-b.position)
            if(!paged)cursor=details.conversation?.next || ""
            else if(!cursor && details.conversation?.next)cursor=rows[rows.length-1]?.id || ""
        }
        failure=details.conversationError || ""
        if(paged)refreshTail()
    }
    onDetailsChanged:reload()
    onTaskIdChanged:{loadedRun="";rows=[];opened=({});cursor="";Qt.callLater(reload)}
    function more(){const after=cursor;const result=readPage(cursor);if(result.error || result.conversationError){failure=result.error || result.conversationError;return}const merged=new Map(rows.map(row=>[row.id,row]));for(const row of result.conversation?.items || [])merged.set(row.id,row);rows=Array.from(merged.values()).sort((a,b)=>a.position-b.position);cursor=result.conversation?.next || "";paged=true;tailAfter=after}
    function refreshTail(){
        const result=readPage(tailAfter)
        if(result.error || result.conversationError){failure=result.error || result.conversationError;return}
        const merged=new Map(rows.map(row=>[row.id,row]));for(const row of result.conversation?.items || [])merged.set(row.id,row)
        const next=Array.from(merged.values()).sort((a,b)=>a.position-b.position)
        if(JSON.stringify(rows)!==JSON.stringify(next))rows=next
        cursor=result.conversation?.next || ""
    }
    Timer {interval:2000;repeat:true;running:root.visible && root.paged && [1,2,3].includes(root.details.task?.state);onTriggered:root.refreshTail()}
    Label {visible:!root.compact;Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.get("仅显示本次执行的实际消息与操作，不代表模型内部思考。");color:Design.Theme.muted;font.pixelSize:12}
    ScrollView {
        id:scroll;Layout.fillWidth:true;Layout.fillHeight:true;contentWidth:availableWidth;clip:true
        ColumnLayout {width:Math.min(scroll.availableWidth,root.compact?820:scroll.availableWidth);x:(scroll.availableWidth-width)/2;spacing:root.compact?24:20
            Repeater {
                model:root.messageIds
                delegate:ColumnLayout {
                    id:messageRow
                    required property string modelData
                    readonly property var record:root.rows.find(row=>row.id===modelData) || ({})
                    readonly property bool expanded:!!root.opened[modelData]
                    Layout.fillWidth:true;spacing:8
                    RowLayout {
                        visible:!root.compact;Layout.fillWidth:true
                        Label {text:(messageRow.record.role===2?(root.details.task?.member || root.details.task?.role || "")+" · ":"")+Design.UiText.get(messageRow.record.role===1?"任务指令":messageRow.record.role===2?"AI 回复":messageRow.record.role===3?"工具记录":"执行状态");color:Design.Theme.text;font.weight:Font.DemiBold}
                        Item {Layout.fillWidth:true}
                        Label {text:Qt.formatDateTime(new Date(messageRow.record.time),"MM-dd hh:mm:ss");color:Design.Theme.muted;font.pixelSize:11}
                    }
                    Label {visible:!root.compact && messageRow.record.role!==2 && !messageRow.expanded;Layout.fillWidth:true;text:messageRow.record.role===1?Design.UiText.get("查看本次任务的完整指令与上下文"):(messageRow.record.title || messageRow.record.text || "").replace(/\s+/g," ");textFormat:Text.PlainText;maximumLineCount:2;wrapMode:Text.Wrap;elide:Text.ElideRight;color:Design.Theme.secondary}
                    Design.DialogAction {visible:messageRow.record.role!==2;Layout.maximumWidth:messageRow.width;clip:true;quiet:true;
                        contentItem:Text {text:parent.text;textFormat:Text.PlainText;font:parent.font;color:Design.Theme.secondary;elide:Text.ElideRight;verticalAlignment:Text.AlignVCenter}
                        text:root.compact?(messageRow.expanded?"⌄ ":"› ")+(messageRow.record.role===1?Design.UiText.get("任务指令"):(messageRow.record.title || messageRow.record.text || Design.UiText.get("执行记录")).replace(/\s+/g," ").slice(0,80)):Design.UiText.get(messageRow.expanded?"收起内容":"展开内容");onClicked:root.toggle(messageRow.modelData)}
                    Design.ProjectTaskResult {visible:messageRow.record.role===2 || messageRow.expanded;Layout.fillWidth:true;controller:root.controller;source:messageRow.record.text || "";identity:root.taskId+":"+messageRow.record.id}
                    Design.DialogAction {visible:messageRow.record.truncated===1;quiet:true;text:Design.UiText.get("内容较长，查看原执行会话");onClicked:root.executionRequested()}
                    Rectangle {visible:!root.compact;Layout.fillWidth:true;implicitHeight:1;color:Design.Theme.border}
                }
            }
            Label {visible:!root.rows.filter(row => root.section===2 || (section===0?(row.role===1 || row.role===2):(row.role===3 || row.role===4))).length;text:Design.UiText.get("暂无此类记录");color:Design.Theme.secondary}
            Design.DialogAction {visible:!!root.cursor;text:Design.UiText.get("加载更多记录");onClicked:root.more()}
            Label {visible:!!root.failure;Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.error(root.failure);color:Design.Theme.warning}
        }
    }
}
