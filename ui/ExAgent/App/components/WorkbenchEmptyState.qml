pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design

Rectangle {
    id: root
    property string heading
    property string description
    property string iconName: "folder"
    property string actionText
    property bool actionEnabled: true
    signal actionRequested()
    implicitHeight: body.implicitHeight + 48
    radius: Design.Theme.controlRadius
    color: Design.Theme.surface; border.color: Design.Theme.border
    ColumnLayout {
        id: body
        x: 24; y: 24; width: Math.max(0, root.width - 48); spacing: 10
        Design.Icon { Layout.alignment: Qt.AlignHCenter; name: root.iconName; color: Design.Theme.secondary; implicitWidth: 28; implicitHeight: 28 }
        Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; text: root.heading; textFormat: Text.PlainText; wrapMode: Text.Wrap; color: Design.Theme.text; font.weight: Font.DemiBold }
        Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; text: root.description; textFormat: Text.PlainText; wrapMode: Text.Wrap; color: Design.Theme.secondary }
        Design.DialogAction { Layout.alignment: Qt.AlignHCenter; visible: !!root.actionText; text: root.actionText; enabled: root.actionEnabled; onClicked: root.actionRequested() }
    }
}
