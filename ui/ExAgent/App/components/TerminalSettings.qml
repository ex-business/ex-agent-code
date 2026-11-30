pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import ExAgent.Chat
import ExAgent.App as Design

WorkbenchDialog {
    id: root
    title: "终端设置"
    darkSurface: true
    readonly property color bodyColor: surfaceTokens.panelText
    readonly property color fieldColor: surfaceTokens.panelBase
    readonly property color secondaryColor: surfaceTokens.panelPlaceholderText
    modal: true
    sizeClass: WorkbenchDialog.Normal
    anchors.centerIn: parent
    standardButtons: Dialog.Cancel
    footer: WorkbenchDialogActions {
        primaryText: "保存"
        onCancelled: root.reject()
        onPrimaryRequested: {
            const error=TerminalPreferences.save(shell.text,args.text,commands.text)
            if (error) feedback.sourceText=error
            else root.accept()
        }
    }
    WorkbenchDialog {
        id: displayDialog
        modal: true
        darkSurface: true
        title: "终端显示"
        sizeClass: WorkbenchDialog.Compact
        anchors.centerIn: parent
        footer: WorkbenchDialogActions {
            primaryText: "保存"
            onCancelled: displayDialog.reject()
            onPrimaryRequested: { const error=TerminalPreferences.saveFontSize(fontSize.value); if(error) displayError.sourceText=error; else displayDialog.accept() }
        }
        onOpened: { fontSize.value=TerminalPreferences.values.fontSize; displayError.sourceText="" }
        contentItem: ColumnLayout {
            spacing: 12
            Label { text: Design.UiText.get("终端字号")+" · "+fontSize.value+" px" }
            Slider { id: fontSize; Layout.fillWidth: true; from: 10; to: 24; stepSize: 1; Accessible.name: Design.UiText.get("终端字号") }
            Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: Design.UiText.get("保存后同步终端网格尺寸，运行中的进程继续执行。"); color: displayDialog.surfaceTokens.panelPlaceholderText }
            Label { id: displayError; property string sourceText: ""; text: Design.UiText.get(sourceText); Layout.fillWidth: true; wrapMode: Text.Wrap; visible: !!text }
        }
    }
    onOpened: {
        shell.text=TerminalPreferences.values.shell
        args.text=TerminalPreferences.values.arguments
        commands.text=TerminalPreferences.values.commands
        feedback.sourceText=""
    }
    contentItem: ScrollView {
        clip: true; contentWidth: availableWidth
        implicitHeight: Math.min(body.implicitHeight,root.maximumBodyHeight)
        ColumnLayout {
        id: body
        width: parent.width
        spacing: 10
        DialogAction { text: Design.UiText.get("终端显示"); onClicked: displayDialog.open() }
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: Design.UiText.get("Shell 可执行文件") }
        DialogInput { id: shell; Layout.fillWidth: true; placeholderText: "/bin/zsh" }
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: Design.UiText.get("启动参数 · 每行一个，应用于新终端") }
        ScrollView {
            Layout.fillWidth: true; Layout.preferredHeight: 64
            TextArea { id: args; textFormat: TextEdit.PlainText; wrapMode: TextEdit.NoWrap; selectByMouse: true; font.family: Design.Theme.monoFont; font.pixelSize: 12; color: root.bodyColor; background: Rectangle { color: root.fieldColor; radius: 6 } }
        }
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: Design.UiText.get("快速命令 · 每行一条，选择后填入终端") }
        ScrollView {
            Layout.fillWidth: true; Layout.preferredHeight: 100
            TextArea { id: commands; textFormat: TextEdit.PlainText; wrapMode: TextEdit.NoWrap; selectByMouse: true; font.family: Design.Theme.monoFont; font.pixelSize: 12; color: root.bodyColor; background: Rectangle { color: root.fieldColor; radius: 6 } }
        }
        RowLayout {
            DialogSelect { id: format; model: ["Ghostty", "Warp YAML"]; Layout.fillWidth: true }
            DialogAction { text: Design.UiText.get("导入主题"); onClicked: picker.open() }
            DialogAction { text: Design.UiText.get("恢复默认"); onClicked: TerminalPreferences.resetTheme() }
        }
        Label { id: feedback; property string sourceText: ""; text: Design.UiText.get(sourceText); Layout.fillWidth: true; visible: !!text; wrapMode: Text.Wrap; color: root.secondaryColor }
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: Design.UiText.get("⌘C / ⌘V 复制粘贴 · ⌘← / → 行首行尾 · ⌥← / → 按词移动"); color: root.secondaryColor; font.pixelSize: 12 }
    }
    }
    FileDialog {
        id: picker
        title: Design.UiText.get("导入终端主题")
        onAccepted: feedback.sourceText=TerminalPreferences.importTheme(selectedFile,format.currentIndex) || "主题已应用"
    }
}
