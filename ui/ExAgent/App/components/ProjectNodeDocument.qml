pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design
// 每次只阅读一份执行成果；原文保持可查，批注固定到任务和内容摘要。
Design.WorkbenchDialog {
    id: dialog
    required property var controller
    property string releaseId: ""
    property string taskId: ""
    property var document: ({})
    property string failure: ""
    property bool raw: false
    readonly property string displaySource: {
        const source=document.source || ""
        if(raw)return source
        try {
            const json=JSON.parse(source)
            if(typeof json.summary === "string")return json.summary
            if(Array.isArray(json.tasks))return json.tasks.map(t => "## " + t.title + "\n\n" + t.prompt).join("\n\n")
        }catch(error){}
        return source
    }
    function present(release,task) {
        releaseId=release;taskId=task;raw=false;quote.clear();comment.text="";failure=""
        document=controller.teamRuntime.projectVersionDocument(release,task)
        if(document.id)open()
    }
    Connections {target: dialog.controller.teamRuntime; function onChanged(){ if(dialog.visible)dialog.document=dialog.controller.teamRuntime.projectVersionDocument(dialog.releaseId,dialog.taskId) }}
    title: Design.UiText.get("节点文档") + " · " + (document.title || "")
    sizeClass: Design.WorkbenchDialog.Tool
    anchors.centerIn: Overlay.overlay
    contentItem: ScrollView {
        id: body;contentWidth: availableWidth;clip: true
        ColumnLayout {
            width: body.availableWidth;spacing: 14
            Flow {
                Layout.fillWidth: true;spacing: 8
                Design.DialogAction { text: Design.UiText.get(dialog.raw ? "排版阅读" : "查看原文");quiet: true;onClicked: dialog.raw=!dialog.raw }
                Design.DialogAction { text: Design.UiText.get("复制文档");quiet: true;onClicked: dialog.controller.copyText(dialog.document.source || "") }
            }
            Label { Layout.fillWidth: true;wrapMode: Text.Wrap;text: Design.UiText.get("批注绑定此执行成果；不会自动发给 Agent 或放行审批。");color: Design.Theme.secondary }
            Design.ProjectTaskResult { visible: !dialog.raw; Layout.fillWidth: true;controller: dialog.controller;identity: dialog.taskId + ":" + dialog.document.digest + ":" + dialog.raw;source: dialog.displaySource }
            TextArea {
                visible: dialog.raw; Layout.fillWidth: true; readOnly: true; selectByMouse: true
                text: dialog.document.source || ""; textFormat: TextEdit.PlainText; wrapMode: TextEdit.Wrap
                color: Design.Theme.text; font.family: Design.Theme.monoFont
                background: Rectangle {color: Design.Theme.surface;radius: Design.Theme.controlRadius}
            }
            Label {text: Design.UiText.get("独立交付文件"); color: Design.Theme.text; font.bold: true}
            Repeater {
                model: dialog.document.outputs?.items || []
                delegate: Design.DialogAction {
                    required property var modelData
                    Layout.fillWidth: true; text: Design.UiText.get(modelData.title) + " · " + modelData.file
                    onClicked: Qt.openUrlExternally(modelData.url)
                }
            }
            Label { visible: !!dialog.document.outputs?.missing?.length; Layout.fillWidth: true; wrapMode: Text.Wrap; text: Design.UiText.get("部分引用文件不存在或不在授权目录，未作为交付产物收集。"); color: Design.Theme.warning }
            Rectangle { Layout.fillWidth: true;implicitHeight: 1;color: Design.Theme.border }
            Label { text: Design.UiText.get("文档批注");color: Design.Theme.text;font.bold: true }
            Repeater {
                model: dialog.document.annotations || []
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true;spacing: 6
                    Label { visible: !!parent.modelData.quote;Layout.fillWidth: true;textFormat: Text.PlainText;wrapMode: Text.Wrap;text: parent.modelData.quote;color: Design.Theme.secondary }
                    TextArea { Layout.fillWidth: true;readOnly: true;selectByMouse: true;wrapMode: TextEdit.Wrap;textFormat: TextEdit.PlainText;text: parent.modelData.text;color: Design.Theme.text;background: Rectangle {color: Design.Theme.surface;radius: Design.Theme.controlRadius} }
                    Label { text: parent.modelData.createdAt;color: Design.Theme.muted;font.pixelSize: 11 }
                }
            }
            Design.DialogInput { id: quote;Layout.fillWidth: true;maximumLength: 1000;placeholderText: Design.UiText.get("引用原文（可选，粘贴需要批注的片段）");Accessible.name: placeholderText }
            Design.DialogTextArea { id: comment;Layout.fillWidth: true;Layout.preferredHeight: 100;placeholderText: Design.UiText.get("批注内容"); Accessible.name: Design.UiText.get("批注内容") }
            Design.DialogAction {
                text: Design.UiText.get("添加批注");enabled: !!comment.text.trim() && comment.text.length<=2000 && dialog.controller.teamRuntime.writable
                onClicked: {
                    if(dialog.controller.teamRuntime.annotateProjectDocument({release:dialog.releaseId,task:dialog.taskId,digest:dialog.document.digest,quote:quote.text,text:comment.text.trim()})) {
                        dialog.document=dialog.controller.teamRuntime.projectVersionDocument(dialog.releaseId,dialog.taskId);quote.clear();comment.text="";dialog.failure=""
                    }else dialog.failure=dialog.controller.teamRuntime.versionError
                }
            }
            Label { visible: !!dialog.failure;Layout.fillWidth: true;wrapMode: Text.Wrap;text: Design.UiText.error(dialog.failure);color: Design.Theme.warning }
        }
    }
    footer: Design.WorkbenchDialogActions {primaryText: Design.UiText.get("完成");onPrimaryRequested: dialog.close();onCancelled: dialog.close()}
}
