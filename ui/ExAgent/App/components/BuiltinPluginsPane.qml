pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design
ColumnLayout {
    id: pane
    required property var entries
    property real maximumHeight: 420
    signal configureRequested(string route)
    signal enabledRequested(var entry)
    function dependencyNames(ids) {
        return ids.map(id => {const item=pane.entries.find(p=>p.id===id);return item?Design.UiText.get(item.name):id}).join(" · ")
    }
    Design.PluginEntryModel { id: pluginRows; entries: pane.entries.filter(p=>(p.name+" "+p.id+" "+p.description).toLowerCase().includes(filter.text.trim().toLowerCase())) }
    Design.DialogInput { id: filter; Layout.fillWidth: true; placeholderText: Design.UiText.get("筛选内置插件") }
    Label { id: explanation; Layout.fillWidth: true; wrapMode: Text.Wrap; color: Design.Theme.secondary; text: Design.UiText.get("可用表示模块随宿主装配，不代表正在执行任务。仅已实现安全停止的模块提供启停开关。"); textFormat: Text.PlainText }
    ListView {
        id: list
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredHeight: Math.max(100, Math.min(pane.maximumHeight-filter.implicitHeight-explanation.implicitHeight-2*pane.spacing,contentHeight))
        clip: true; spacing: 18; reuseItems: true
        model: pluginRows
        ScrollBar.vertical: ScrollBar {}
        delegate: ColumnLayout {
            id: row
            required property var payload
            readonly property var modelData: payload
            width: ListView.view.width-14; spacing: 6
            Label { Layout.fillWidth: true; text: Design.UiText.get(row.modelData.name); font.weight: Font.DemiBold; textFormat: Text.PlainText; wrapMode: Text.Wrap }
            Label { Layout.fillWidth: true; color: Design.Theme.secondary; text: row.modelData.id; textFormat: Text.PlainText; elide: Text.ElideRight }
            Design.PluginRuntimeStatus { runtimeState: row.modelData.runtimeState; activeTasks: row.modelData.activeTasks }
            Label { Layout.fillWidth: true; text: Design.UiText.get(row.modelData.description); wrapMode: Text.Wrap; textFormat: Text.PlainText }
            Label { Layout.fillWidth: true; text: Design.UiText.get("依赖")+" · "+(pane.dependencyNames(row.modelData.dependencies) || Design.UiText.get("无内置插件依赖")); color: Design.Theme.secondary; wrapMode: Text.Wrap; textFormat: Text.PlainText }
            Label { Layout.fillWidth: true; text: Design.UiText.get(row.modelData.stopReason || row.modelData.stopPolicy); color: row.modelData.stopReason?Design.Theme.danger:Design.Theme.secondary; wrapMode: Text.Wrap; textFormat: Text.PlainText; font.pixelSize: 12 }
            Flow { Layout.fillWidth: true; spacing: 6
                Design.DialogAction { visible: !!row.modelData.configuration; text: Design.UiText.get("打开配置")+" · "+Design.UiText.get(row.modelData.name); onClicked: pane.configureRequested(row.modelData.configuration) }
                Design.DialogAction { visible: row.modelData.canDisable===1; text: Design.UiText.get(row.modelData.enabled===1?"停用插件":"启用插件"); enabled: row.modelData.canChangeEnabled===1 && (row.modelData.enabled===0 || !row.modelData.stopReason); onClicked: pane.enabledRequested(row.modelData) }
            }
            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Design.Theme.border }
        }
        Label { visible: list.count===0; width: list.width; text: Design.UiText.get("没有匹配的内置插件"); horizontalAlignment: Text.AlignHCenter; color: Design.Theme.secondary }
    }
}
