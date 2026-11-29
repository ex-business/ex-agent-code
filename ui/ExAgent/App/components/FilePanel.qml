pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.Chat
import ExAgent.App as Design

Rectangle {
    id: root
    required property WorkspaceController workspace
    required property ChatController controller
    property string locatedPath: ""
    property bool renderedMarkdown: true
    readonly property bool hasPreview: !!workspace.activePath
    readonly property bool horizontalPreview: width >= 760
    readonly property int matchingCount: workspace.entries.filter(item => !filter.text || item.path.toLowerCase().includes(filter.text.toLowerCase())).length
    function revealDirectory(path) {
        // 先展开当前文件祖先，避免面包屑指向尚未展开的目录。
        if (path && workspace.activePath) workspace.revealFile(workspace.activePath)
        const row = workspace.entries.findIndex(item => item.path === path)
        filter.clear(); locatedPath = path; files.forceLayout()
        if (row < 0 && !path) files.positionViewAtBeginning()
        if (row >= 0) { files.currentIndex = row; files.positionViewAtIndex(row, ListView.Contain) }
    }
    function locateCurrent() {
        const row = workspace.revealFile(workspace.activePath)
        if (row < 0) return
        filter.clear(); locatedPath = workspace.activePath

        files.currentIndex = row
        files.forceLayout(); files.positionViewAtIndex(row, ListView.Contain)
    }
    color: Design.Theme.background
    Connections {
        target: root.workspace
        function onFileActivated() { root.locatedPath="" }
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 9
            spacing: 5
            Design.FileBreadcrumbs {
                Layout.fillWidth: true
                parts: [root.workspace.rootPath.split("/").pop() || Design.UiText.get("工作区")].concat(root.hasPreview ? root.workspace.activePath.split("/") : [])
                hasFile: root.hasPreview
                onDirectoryRequested: (index, anchor) => {
                    const segments = root.workspace.activePath.split("/")
                    const path = index ? segments.slice(0, index).join("/") : ""
                    directoryMenu.browse(root.hasPreview && index === segments.length ? segments.slice(0,-1).join("/") : path, anchor)
                }
            }
            Design.IconButton { iconName: "search"; tooltip: Design.UiText.get("定位当前文件"); enabled: root.hasPreview; onClicked: root.locateCurrent() }
            Design.IconButton { iconName: "branch"; tooltip: Design.UiText.get("工作区变更"); enabled: !!root.workspace.rootPath; onClicked: gitDialog.open() }
            Design.IconButton { visible: root.hasPreview && root.workspace.viewer.sourceToggle===true; iconName: "code"; tooltip: Design.UiText.get("切换源码和预览"); onClicked: filePreview.togglePreview() }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Design.Theme.border }
        RowLayout {
            Layout.fillWidth: true; Layout.margins: 9
            TextField {
                id: filter
                Layout.fillWidth: true; implicitHeight: 28
                placeholderText: Design.UiText.get("筛选已展开目录…"); font.pixelSize: 12; color: Design.Theme.text
                leftPadding: 28
                background: Rectangle { radius: 14; color: Design.Theme.background; border.color: Design.Theme.border; Design.Icon { x: 10; anchors.verticalCenter: parent.verticalCenter; name: "search"; width: 13; height: 13 } }
            }
            Design.IconButton { visible: !!filter.text; iconName: "close"; tooltip: Design.UiText.get("清空筛选"); onClicked: filter.clear() }
            Design.IconButton { iconName: "refresh"; tooltip: "刷新文件列表"; onClicked: root.workspace.refresh() }
        }
        Text {
            visible: root.matchingCount === 0
            Layout.fillWidth: true; Layout.margins: 16; wrapMode: Text.Wrap
            text: Design.UiText.get(filter.text ? "没有匹配项，可清空筛选或展开其他目录。" : "当前工作区没有可显示的文件。")
            color: Design.Theme.secondary; font.pixelSize: 12
        }
        Text { visible: root.workspace.error.length > 0; Layout.fillWidth: true; Layout.margins: 12; text: Design.UiText.get(root.workspace.error); textFormat: Text.PlainText; wrapMode: Text.Wrap; color: Design.Theme.warning; font.pixelSize: 12 }
        // 窄栏上下排列，宽栏左右排列；打开文件始终保留目录树。
        SplitView {
            Layout.fillWidth: true; Layout.fillHeight: true
            orientation: root.horizontalPreview ? Qt.Horizontal : Qt.Vertical
        ListView {
            id: files
            SplitView.fillWidth: !root.hasPreview
            SplitView.fillHeight: !root.hasPreview || root.horizontalPreview
            SplitView.preferredWidth: 220; SplitView.minimumWidth: 120
            SplitView.preferredHeight: root.hasPreview ? 180 : 400; SplitView.minimumHeight: 90
            clip: true; reuseItems: true
            model: root.workspace.entries
            ScrollBar.vertical: ScrollBar { width: 5 }
            delegate: Button {
                id: entry
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                required property var modelData
                width: files.width
                height: filter.text.length === 0 || modelData.path.toLowerCase().includes(filter.text.toLowerCase()) ? 29 : 0
                visible: height > 0
                leftPadding: 10 + modelData.depth * 16
                Accessible.name: (modelData.directory ? "文件夹 " : "预览文件 ") + modelData.path
                onClicked: {
                    if (modelData.directory) root.workspace.open(root.workspace.rootPath + "/" + modelData.path)
                    else root.workspace.openWorkspaceFile(modelData.path)
                }
                background: Rectangle { radius: 5; color: entry.modelData.path === root.locatedPath || entry.modelData.path === root.workspace.activePath ? Design.Theme.selected : entry.hovered ? Design.Theme.hover : "transparent" }
                contentItem: RowLayout {
                    spacing: 6
                    Design.Icon { name: entry.modelData.directory ? entry.modelData.expanded ? "down" : "right" : "file"; implicitWidth: 13; implicitHeight: 13 }
                    Text { text: entry.modelData.name; textFormat: Text.PlainText; Layout.fillWidth: true; elide: Text.ElideMiddle; font.pixelSize: 12; color: Design.Theme.text }
                    Design.IconButton {
                        visible: !entry.modelData.directory && (entry.hovered || entry.activeFocus || activeFocus || root.locatedPath === entry.modelData.path)
                        implicitWidth: 26; implicitHeight: 26; iconSize: 14
                        iconName: "branch"; tooltip: Design.UiText.get("查看文件差异")
                        onClicked: {
                            gitDialog.open()
                            changes.showPath(entry.modelData.path)
                        }
                    }
                }
            }
        }
        Design.FilePreview { id: filePreview; visible: root.hasPreview; SplitView.fillWidth: true; SplitView.fillHeight: true; SplitView.minimumWidth: 220; SplitView.minimumHeight: 160; workspace: root.workspace; controller: root.controller; renderedMarkdown: root.renderedMarkdown }
        }
    }
    Design.ContextMenu {
        id: directoryMenu
        property var entries: []
        property var origin
        property string pendingDirectory: ""
        // 等菜单关闭完成后再打开下一层，避免退出动画吞掉重开请求。
        onClosed: if (pendingDirectory) { const path = pendingDirectory; pendingDirectory = ""; Qt.callLater(() => browse(path, null)) }
        function browse(path, anchor) {
            entries = root.workspace.directoryEntries(path)
            if (anchor) origin = anchor
            popup(origin, 0, origin.height)
        }
        Repeater {
            model: directoryMenu.entries
            delegate: Design.ContextMenuItem {
                required property var modelData
                text: modelData.name
                iconName: modelData.directory ? "folder" : "file"
                onTriggered: {
                    if (modelData.directory) directoryMenu.pendingDirectory = modelData.path
                    else root.workspace.openWorkspaceFile(modelData.path)
                }
            }
        }
        Design.ContextMenuItem { visible: directoryMenu.entries.length === 0; enabled: false; text: Design.UiText.get("目录为空或不可访问") }
    }
    Design.WorkbenchDialog {
        id: gitDialog
        title: "工作区变更"; sizeClass: Design.WorkbenchDialog.Tool
        parent: Overlay.overlay; anchors.centerIn: Overlay.overlay; modal: true
        standardButtons: Dialog.Close
        contentItem: Design.WorkspaceGitChanges {
            id: changes
            chat: root.controller
            writable: root.workspace.writableWorkspace
            folder: root.workspace.rootPath
            implicitHeight: Math.min(560, gitDialog.maximumBodyHeight)
            onOpenRequested: path => { root.workspace.openWorkspaceFile(path); gitDialog.close() }
            onRevealRequested: path => {
                const row = root.workspace.revealFile(path)
                if (row < 0) return
                filter.clear()
                root.locatedPath = path
                files.currentIndex = row
                files.forceLayout()
                files.positionViewAtIndex(row, ListView.Contain)
                files.forceActiveFocus(); gitDialog.close()
            }
        }

    }
}
