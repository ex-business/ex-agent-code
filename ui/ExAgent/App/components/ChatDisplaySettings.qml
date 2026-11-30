pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import ExAgent.Chat
import ExAgent.App as Design
Design.WorkbenchDialog {
    id: dialog
    title: "聊天显示设置"
    modal: true; parent: Overlay.overlay; anchors.centerIn: parent
    property string projectId
    property string editingProject
    property int scope: 1
    property int expected: 0
    property var draft: ({})
    property string failure
    property var incoming: ({})
    function loadScope() {
        const snapshot=ChatConfiguration.snapshot(editingProject)
        expected=snapshot.revision
        draft=Object.assign({},scope===1 ? snapshot.global : snapshot.overrides)
        failure=snapshot.writable ? "" : ChatConfiguration.error; incoming={}
    }
    function begin() { editingProject=projectId; scope=1; loadScope(); open() }
    function set(key,value) { const next=Object.assign({},draft);next[key]=value;draft=next }
    function effective(key) { return draft[key] ?? ChatConfiguration.snapshot(editingProject).global[key] }
    FileDialog {
        id: importFile; title:Design.UiText.get("导入聊天显示配置"); nameFilters:["JSON (*.json)"]
        onAccepted: {
            const candidate=ChatConfiguration.previewImport(selectedFile)
            if (!candidate.format) dialog.failure=ChatConfiguration.error
            else if (candidate.scope!==dialog.scope) dialog.failure="导入文件作用域与当前选择不同，请切换作用域后重试。"
            else {dialog.incoming=candidate;dialog.failure="";importReview.open()}
        }
    }
    FileDialog {
        id: exportFile; title:Design.UiText.get("导出聊天显示配置"); fileMode:FileDialog.SaveFile
        defaultSuffix:"json"; nameFilters:["JSON (*.json)"]
        onAccepted: if(!ChatConfiguration.exportConfig(selectedFile,dialog.scope,dialog.editingProject)) dialog.failure=ChatConfiguration.error
    }
    Design.WorkbenchDialog {
        id: importReview; title:"预览导入配置"; modal:true; parent:Overlay.overlay; anchors.centerIn:parent
        contentItem: ColumnLayout {
            Label { Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.get("仅导入下列显示参数；加载到草稿后仍需点击保存。") }
            Repeater {
                model:Object.keys(dialog.incoming.values || {})
                delegate: Label { required property string modelData; Layout.fillWidth:true;wrapMode:Text.Wrap;textFormat:Text.PlainText;text:modelData+": "+dialog.incoming.values[modelData] }
            }
        }
        footer:Design.WorkbenchDialogActions {
            primaryText:"载入草稿"; onCancelled:importReview.close()
            onPrimaryRequested:{ dialog.draft=Object.assign({},dialog.incoming.values); importReview.close() }
        }
    }
    contentItem: ScrollView {
        id: scroll;clip:true;contentWidth:availableWidth
        implicitHeight:Math.min(body.implicitHeight,dialog.maximumBodyHeight)
        ColumnLayout {
            id:body;width:scroll.availableWidth;spacing:12
            Design.DialogSelect {
                Layout.fillWidth:true;model:dialog.editingProject ? ["全局设置","当前项目覆盖"] : ["全局设置"]
                translateOptions:true;currentIndex:dialog.scope-1
                onActivated:{dialog.scope=currentIndex+1;dialog.loadScope()}
            }
            Label { Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.get("修改先保存在草稿中；保存后生效。切换作用域会放弃当前未保存草稿。");color:Design.Theme.secondary }
            Label { Layout.fillWidth:true;wrapMode:Text.Wrap;text:Design.UiText.get(dialog.scope===1 ? "项目宽度与行距覆盖优先于全局；折叠和跟随始终使用全局设置。" : "仅覆盖当前项目的宽度与行距；移除覆盖后重新使用全局值。");color:Design.Theme.secondary }
            Label { text:Design.UiText.get("正文最大宽度")+" · "+dialog.effective("textWidth")+" px" }
            Label { visible:dialog.scope===2; text:Design.UiText.get(dialog.draft.textWidth===undefined ? "来源：全局" : "来源：项目覆盖");color:Design.Theme.secondary }
            Slider { Layout.fillWidth:true;from:480;to:1100;stepSize:20;value:dialog.effective("textWidth");Accessible.name:Design.UiText.get("正文最大宽度");onMoved:dialog.set("textWidth",Math.round(value)) }
            Label { text:Design.UiText.get("正文行距")+" · "+dialog.effective("linePercent")+"%" }
            Label { visible:dialog.scope===2;text:Design.UiText.get(dialog.draft.linePercent===undefined ? "来源：全局" : "来源：项目覆盖");color:Design.Theme.secondary }
            Slider { Layout.fillWidth:true;from:120;to:200;stepSize:10;value:dialog.effective("linePercent");Accessible.name:Design.UiText.get("正文行距");onMoved:dialog.set("linePercent",Math.round(value)) }
            Label { visible:dialog.scope===1;text:Design.UiText.get("新工具分组默认状态") }
            Design.DialogSelect { visible:dialog.scope===1;Layout.fillWidth:true;model:["展开","折叠"];translateOptions:true;currentIndex:dialog.effective("foldMode")-1;onActivated:dialog.set("foldMode",currentIndex+1) }
            Label { visible:dialog.scope===1;text:Design.UiText.get("新消息跟随") }
            Design.DialogSelect { visible:dialog.scope===1;Layout.fillWidth:true;model:["在底部时自动跟随","手动回到最新消息"];translateOptions:true;currentIndex:dialog.effective("followMode")-1;onActivated:dialog.set("followMode",currentIndex+1) }
            Flow {
                Layout.fillWidth:true;spacing:8
                Design.DialogAction { text:Design.UiText.get("导入…");onClicked:importFile.open() }
                Design.DialogAction { text:Design.UiText.get("导出已保存配置…");onClicked:exportFile.open() }
                Design.DialogAction { text:Design.UiText.get(dialog.scope===1 ? "恢复默认值" : "移除项目覆盖");onClicked:dialog.draft=dialog.scope===1 ? {textWidth:760,linePercent:150,foldMode:1,followMode:1} : {} }
            }
            Label { Layout.fillWidth:true;visible:!!dialog.failure;wrapMode:Text.Wrap;textFormat:Text.PlainText;text:Design.UiText.get(dialog.failure);color:Design.Theme.danger }
        }
    }
    footer:Design.WorkbenchDialogActions {
        primaryText:"保存设置";onCancelled:dialog.close()
        onPrimaryRequested:{if(ChatConfiguration.apply(dialog.scope,dialog.editingProject,dialog.draft,dialog.expected))dialog.close();else dialog.failure=ChatConfiguration.error}
    }
}
