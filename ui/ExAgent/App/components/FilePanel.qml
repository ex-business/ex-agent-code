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
    property string browsingRoot: ""
    property string directoryPath: ""
    property var directoryItems: []
    readonly property bool showingFilePath: hasPreview && directoryPath === workspace.activePath.split("/").slice(0,-1).join("/")
    readonly property var breadcrumbSegments: showingFilePath ? workspace.activePath.split("/") : directoryPath ? directoryPath.split("/") : []
    readonly property int matchingCount: directoryItems.filter(item => !filter.text || item.name.toLowerCase().includes(filter.text.toLowerCase())).length
    // 浏览位置独立于工作区根和编辑页签，进入目录不修改目录树展开状态。
    function browseDirectory(path) {
        directoryPath = path
        directoryItems = workspace.directoryEntries(path)
        filter.clear(); files.positionViewAtBeginning()
    }
    function locateCurrent() {
        browseDirectory(workspace.activePath.split("/").slice(0,-1).join("/"))
        locatedPath = workspace.activePath
        const row = directoryItems.findIndex(item => item.path === locatedPath)
        if (row >= 0) { files.currentIndex = row; files.forceLayout(); files.positionViewAtIndex(row, ListView.Contain) }
    }
    Component.onCompleted: { browsingRoot = workspace.rootPath; browseDirectory("") }
    color: Design.Theme.background
    Connections {
        target: root.workspace
        function onFileActivated() { if (root.hasPreview) root.locateCurrent() }
        function onFilesChanged() { const changed = root.browsingRoot !== root.workspace.rootPath; root.browsingRoot = root.workspace.rootPath; root.browseDirectory(changed ? "" : root.directoryPath) }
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
                parts: [root.workspace.rootPath.split("/").pop() || Design.UiText.get("工作区")].concat(root.breadcrumbSegments)
                hasFile: root.showingFilePath
                onDirectoryRequested: (index, anchor) => {
                    if (root.showingFilePath && index === root.breadcrumbSegments.length) root.locateCurrent()
                    else root.browseDirectory(root.breadcrumbSegments.slice(0,index).join("/"))
                }
            }
            Design.IconButton { iconName: "back"; tooltip: Design.UiText.get("上一级目录"); enabled: !!root.directoryPath; onClicked: root.browseDirectory(root.directoryPath.split("/").slice(0,-1).join("/")) }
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
                placeholderText: Design.UiText.get("筛选当前目录…"); font.pixelSize: 12; color: Design.Theme.text
                leftPadding: 28
                background: Rectangle { radius: 14; color: Design.Theme.background; border.color: Design.Theme.border; Design.Icon { x: 10; anchors.verticalCenter: parent.verticalCenter; name: "search"; width: 13; height: 13 } }
            }
            Design.IconButton { visible: !!filter.text; iconName: "close"; tooltip: Design.UiText.get("清空筛选"); onClicked: filter.clear() }
            Design.IconButton { iconName: "refresh"; tooltip: "刷新文件列表"; onClicked: root.workspace.refresh() }
        }
        Text {
            visible: root.matchingCount === 0
            Layout.fillWidth: true; Layout.margins: 16; wrapMode: Text.Wrap
            text: Design.UiText.get(filter.text ? "没有匹配项，可清空筛选或进入其他目录。" : "当前目录没有可显示的文件。")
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
            model: root.directoryItems
            ScrollBar.vertical: ScrollBar { width: 5 }
            delegate: Button {
                id: entry
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                required property var modelData
                width: files.width
                height: filter.text.length === 0 || modelData.name.toLowerCase().includes(filter.text.toLowerCase()) ? 29 : 0
                visible: height > 0
                leftPadding: 10
                Accessible.name: (modelData.directory ? "文件夹 " : "预览文件 ") + modelData.path
                onClicked: {
                    if (modelData.directory) root.browseDirectory(modelData.path)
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
                root.browseDirectory(path.split("/").slice(0,-1).join("/"))
                root.locatedPath = path
                files.forceActiveFocus(); gitDialog.close()
            }
        }

    }
}
