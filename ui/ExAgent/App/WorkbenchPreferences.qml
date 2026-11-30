pragma Singleton
import QtQuick
import QtCore

// 仅控制工作台展示；不删除样本，不扩大任何后台执行权限。
Settings {
    category: "Workbench"
    property int developerMode: 0 // 0关闭、1开启；默认不展示诊断与样例。
}
