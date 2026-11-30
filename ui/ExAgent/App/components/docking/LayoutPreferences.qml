pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import ExAgent.App as Design
Design.WorkbenchDialog {
    id: dialog
    required property var host
    title: "布局设置"
    modal: true; parent: Overlay.overlay; anchors.centerIn: parent
    standardButtons: Dialog.Close
    contentItem: Design.LayoutSettingsPane { host: dialog.host; maximumHeight: dialog.maximumBodyHeight; onArrangingRequested: dialog.close() }
}
