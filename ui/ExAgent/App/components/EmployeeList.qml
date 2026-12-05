pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ExAgent.App as Design
ListView {
    id:root
    property var employees:[]
    property string selectedId:""
    signal selected(string member)
    clip:true;reuseItems:true;cacheBuffer:250;spacing:2;model:employees
    ScrollBar.vertical:ScrollBar {}
    delegate:AbstractButton {
        id:entry
        required property var modelData
        width:ListView.view.width;implicitHeight:52;hoverEnabled:true;padding:8
        Accessible.name:modelData.name+" · "+modelData.position
        onClicked:root.selected(modelData.id)
        background:Rectangle {radius:Design.Theme.controlRadius;color:root.selectedId===entry.modelData.id?Design.Theme.selected:entry.hovered?Design.Theme.hover:"transparent";border.color:entry.visualFocus?Design.Theme.accent:"transparent"}
        contentItem:ColumnLayout {
            spacing:3
            RowLayout {Layout.fillWidth:true
                Label {Layout.fillWidth:true;text:entry.modelData.name+(entry.modelData.position!==entry.modelData.name?" · "+entry.modelData.position:"");textFormat:Text.PlainText;elide:Text.ElideRight;font.weight:Font.DemiBold;color:Design.Theme.text}
                Rectangle {implicitWidth:6;implicitHeight:6;radius:3;color:entry.modelData.active>0?Design.Theme.accent:Design.Theme.muted}
            }

            Label {Layout.fillWidth:true;text:entry.modelData.active>0?Design.UiText.get("执行中"):Design.UiText.get("最近工作")+" · "+(entry.modelData.latestTitle || Design.UiText.get("暂无工作记录"));textFormat:Text.PlainText;elide:Text.ElideRight;color:Design.Theme.muted;font.pixelSize:11}
        }
    }
}
