pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import ExAgent.App as Design
// 保留原弹框入口，阅读与批注逻辑统一复用节点阅读器。
Design.WorkbenchDialog {
    id:dialog
    required property var controller
    property string releaseId:""
    property string taskId:""
    property var document:({})
    signal executionRequested(string task)
    function present(release,task){releaseId=release;taskId=task;document=controller.teamRuntime.projectVersionDocument(release,task);if(document.id)open()}
    title:document.title || Design.UiText.get("节点文档")
    sizeClass:Design.WorkbenchDialog.Tool
    anchors.centerIn:Overlay.overlay
    contentItem:Design.NodeDocumentReader {controller:dialog.controller;releaseId:dialog.releaseId;taskId:dialog.taskId;document:dialog.document;onRefreshRequested:dialog.document=dialog.controller.teamRuntime.projectVersionDocument(dialog.releaseId,dialog.taskId);onExecutionRequested:task=>{dialog.close();dialog.executionRequested(task)}}
    footer:Design.WorkbenchDialogActions {primaryText:Design.UiText.get("完成");onPrimaryRequested:dialog.close();onCancelled:dialog.close()}
}
