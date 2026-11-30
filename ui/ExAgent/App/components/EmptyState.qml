pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design

Item {
    id: root
    signal promptSelected(string prompt)
    signal previewRequested()
    readonly property bool compact: height < 260
    ColumnLayout {
        anchors.centerIn: parent
        width: Math.max(0, Math.min(parent.width - 32, 560))
        spacing: root.compact ? 4 : 14
        Rectangle {
            visible: !root.compact
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: 48; implicitHeight: 48; radius: 14
            color: Design.Theme.surface
            Text { anchors.centerIn: parent; text: "ex"; color: Design.Theme.text; font.pixelSize: 23; font.weight: Font.DemiBold; font.letterSpacing: -1 }
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: root.compact ? 0 : 9
            Layout.fillWidth: true; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
            text: Design.UiText.get("一起把想法变成代码")
            color: Design.Theme.text
            font.family: Design.Theme.font
            font.pixelSize: root.compact ? 18 : 26
            font.weight: Font.DemiBold
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            visible: root.height >= 154
            Layout.fillWidth: true; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
            text: Design.UiText.get("从一个问题、一段代码，或一个新想法开始。")
            color: Design.Theme.secondary
            font.pixelSize: 13
        }
        GridLayout {
            columns: root.width < 420 ? 1 : 3
            visible: root.height >= (columns === 1 ? 330 : 220)
            Layout.fillWidth: true
            Layout.topMargin: root.compact ? 2 : 19
            Layout.alignment: Qt.AlignHCenter
            rowSpacing: 8; columnSpacing: 10
            Repeater {
                model: ["解释项目结构", "帮我检查代码", "一起设计新功能"]
                delegate: Button {
                    id: suggestion
                    required property string modelData
                    Layout.fillWidth: true
                    text: Design.UiText.get(modelData)
                    onClicked: root.promptSelected(modelData)
                    background: Rectangle { radius: 10; color: suggestion.hovered ? Design.Theme.hover : "transparent"; border.color: Design.Theme.border }
                    contentItem: Text { text: suggestion.text; color: Design.Theme.secondary; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter }
                    padding: root.compact ? 6 : 12
                }
            }
        }
        Button {
            id: previewButton
            visible: Design.WorkbenchPreferences.developerMode === 1
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 4
            text: Design.UiText.get("预览消息样式") + "  →"
            flat: true
            onClicked: root.previewRequested()
            contentItem: Text { text: previewButton.text; color: previewButton.hovered ? Design.Theme.text : Design.Theme.muted; font.pixelSize: 12 }
            background: Item {}
        }
    }
}
