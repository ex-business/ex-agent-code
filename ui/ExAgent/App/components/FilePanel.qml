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
    property int mode: 0
    property bool renderedMarkdown: true
    readonly property bool splitPreview: width >= 760 && mode === 1
    readonly property int matchingCount: workspace.entries.filter(item => !filter.text || item.path.toLowerCase().includes(filter.text.toLowerCase())).length
    function revealDirectory(path) {
        // 先展开当前文件祖先，避免面包屑指向尚未展开的目录。
        if (path && workspace.activePath) workspace.revealFile(workspace.activePath)
        const row = workspace.entries.findIndex(item => item.path === path)
        mode = 0; filter.clear(); locatedPath = path; files.forceLayout()
        if (row < 0 && !path) files.positionViewAtBeginning()
        if (row >= 0) { files.currentIndex = row; files.positionViewAtIndex(row, ListView.Contain) }
    }
    function locateCurrent() {
        const row = workspace.revealFile(workspace.activePath)
        if (row < 0) return
        filter.clear(); locatedPath = workspace.activePath
        if (!splitPreview) mode = 0
        files.currentIndex = row
        files.forceLayout(); files.positionViewAtIndex(row, ListView.Contain)
    }
    color: Design.Theme.background
    Connections {
        target: root.workspace
        function onFileActivated() { root.locatedPath=""; root.mode=root.workspace.activePath ? 1 : 0 }
        function onPreviewChanged() { if (root.mode === 1 && !root.workspace.activePath) root.mode=0 }
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Design.FileBrowserNavigation {
            Layout.fillWidth: true
            mode: root.mode; hasPreview: !!root.workspace.activePath; hasWorkspace: !!root.workspace.rootPath
            onModeRequested: value => root.mode = value
            onLocateRequested: root.locateCurrent()
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 9
            spacing: 5
            Flickable {
                Layout.fillWidth: true; implicitHeight: 34; clip: true
                contentWidth: crumbs.implicitWidth; contentHeight: height
                Row {
                    id: crumbs; height: parent.height; spacing: 2
                    Repeater {
                        model: [root.workspace.rootPath.split("/").pop() || Design.UiText.get("工作区")].concat(root.mode === 1 ? root.workspace.activePath.split("/") : [])
                        delegate: Button {
                            id: crumb
                            required property int index
                            required property string modelData
                            text: modelData; height: 34; flat: true
                            Accessible.name: Design.UiText.get("浏览路径") + " " + modelData
                            onClicked: root.revealDirectory(index ? root.workspace.activePath.split("/").slice(0,index).join("/") : "")
                            contentItem: Text { text: crumb.text; color: Design.Theme.secondary; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
                            background: Rectangle { radius: Design.Theme.controlRadius; color: crumb.hovered ? Design.Theme.hover : "transparent" }
                        }
                    }
                }
            }
            Design.IconButton { visible: root.mode===1 && root.workspace.viewer.sourceToggle===true; iconName: "code"; tooltip: Design.UiText.get("切换源码和预览"); onClicked: filePreview.togglePreview() }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Design.Theme.border }
        RowLayout {
            visible: root.mode === 0 || root.splitPreview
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
            visible: (root.mode === 0 || root.splitPreview) && root.matchingCount === 0
            Layout.fillWidth: true; Layout.margins: 16; wrapMode: Text.Wrap
            text: Design.UiText.get(filter.text ? "没有匹配项，可清空筛选或展开其他目录。" : "当前工作区没有可显示的文件。")
            color: Design.Theme.secondary; font.pixelSize: 12
        }
        Text { visible: root.workspace.error.length > 0; Layout.fillWidth: true; Layout.margins: 12; text: Design.UiText.get(root.workspace.error); textFormat: Text.PlainText; wrapMode: Text.Wrap; color: Design.Theme.warning; font.pixelSize: 12 }
        RowLayout {
            visible: root.mode !== 2
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 0
        ListView {
            id: files
            visible: root.mode === 0 || root.splitPreview
            Layout.fillWidth: true; Layout.fillHeight: true
            Layout.preferredWidth: root.splitPreview ? 240 : -1
            Layout.maximumWidth: root.splitPreview ? 300 : Infinity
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
                            root.mode = 2
                            changes.showPath(entry.modelData.path)
                        }
                    }
                }
            }
        }
            Rectangle { visible: root.splitPreview; Layout.fillHeight: true; implicitWidth: 1; color: Design.Theme.border }
        Design.FilePreview { id: filePreview; visible: root.mode === 1; Layout.fillWidth: true; Layout.fillHeight: true; workspace: root.workspace; controller: root.controller; renderedMarkdown: root.renderedMarkdown }
        }
        Design.WorkspaceGitChanges {
            id: changes
            chat: root.controller
            writable: root.workspace.writableWorkspace
            visible: root.mode === 2
            folder: root.workspace.rootPath
            Layout.fillWidth: true; Layout.fillHeight: true
            onOpenRequested: path => root.workspace.openWorkspaceFile(path)
            onRevealRequested: path => {
                const row = root.workspace.revealFile(path)
                if (row < 0) return
                filter.clear()
                root.locatedPath = path
                root.mode = 0
                files.currentIndex = row
                files.forceLayout()
                files.positionViewAtIndex(row, ListView.Contain)
                files.forceActiveFocus()
            }
        }

    }
}
