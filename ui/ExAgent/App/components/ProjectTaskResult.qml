pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.Chat
import ExAgent.App as Design
import "NodeDocumentPresentation.js" as Presentation

// 复用工作区的后台 Markdown 准备与聊天正文/代码组件，不另造富文本引擎。
ColumnLayout {
    id: result
    required property var controller
    property string source: ""
    property string identity: ""
    WorkspaceMarkdownModel {
        id: prepared
        source: Presentation.format(result.source, text => Design.UiText.get(text))
        active: result.visible && !!result.source
        filePath: "task-result:" + result.identity
        rootPath: ""
        dark: Design.Theme.dark
        previewWidth: Math.max(16, result.width)
    }
    spacing: 14
    Label { visible: !result.source; text: Design.UiText.get("暂无任务结果"); color: Design.Theme.secondary }
    Label { visible: !!prepared.error; textFormat: Text.PlainText; text: Design.UiText.error(prepared.error); wrapMode: Text.Wrap; Layout.fillWidth: true; color: Design.Theme.warning }
    Repeater {
        model: prepared.blocks
        delegate: Loader {
            id: slot
            required property var modelData
            required property int index
            Layout.fillWidth: true
            sourceComponent: modelData.kind === 1 ? code : prose
            Component {
                id: code
                Design.CodeBlock { code: slot.modelData.text; language: slot.modelData.language; controller: result.controller; messageId: result.identity; blockIndex: slot.index; maximumCodeHeight: 320 }
            }
            Component {
                id: prose
                Design.MarkdownText {
                    id: paragraph
                    block: slot.modelData; messageId: result.identity; blockIndex: slot.index
                    suppliedPresentation: slot.modelData
                    preparation: Design.ProsePreparation { slot: paragraph; source: "" }
                    // 结果不提供文件系统根目录，链接不能借此打开任意本机路径。
                    onLinkActivated: link => { if (/^https?:\/\//i.test(link)) Qt.openUrlExternally(link) }
                }
            }
        }
    }
}
