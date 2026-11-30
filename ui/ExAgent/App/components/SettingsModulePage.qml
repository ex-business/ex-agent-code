pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design

ScrollView {
    id: root
    property var sections: []
    signal moduleRequested(int module)
    clip: true; contentWidth: availableWidth
    ColumnLayout {
        width: root.availableWidth; spacing: 14
        Repeater {
            model: root.sections
            delegate: Rectangle {
                id: card
                required property var modelData
                Layout.fillWidth: true; implicitHeight: body.implicitHeight + 28
                radius: Design.Theme.controlRadius; color: Design.Theme.surface; border.color: Design.Theme.border
                ColumnLayout {
                    id: body; anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 14; spacing: 8
                    Label { text: Design.UiText.get(card.modelData.title); font.weight: Font.DemiBold; color: Design.Theme.text }
                    Label { text: Design.UiText.get(card.modelData.detail); Layout.fillWidth: true; wrapMode: Text.Wrap; color: Design.Theme.secondary }
                    Design.DialogAction { text: Design.UiText.get("配置") + " · " + Design.UiText.get(card.modelData.title); enabled: card.modelData.available !== false; onClicked: root.moduleRequested(card.modelData.module) }
                }
            }
        }
    }
}
