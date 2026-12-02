pragma Singleton
import QtQuick
import ExAgent.Chat

QtObject {
    readonly property bool dark: AppearanceRegistry.dark
    readonly property var metrics: AppearanceRegistry.metrics
    readonly property var typography: AppearanceRegistry.typography
    readonly property var tokens: AppearanceRegistry.colors
    // 终端输出保持深色可读性；外框复用当前深色主题或内置石墨主题。
    readonly property var lightSurfaceTokens: AppearanceRegistry.lightSurfaceColors
    readonly property var terminalTokens: AppearanceRegistry.darkSurfaceColors
    // 图片查看器保持深色底，控件配色跟随同一深色主题配置。
    readonly property var mediaTokens: AppearanceRegistry.darkSurfaceColors
    function toggle() { AppearanceRegistry.theme = dark ? "light" : "dark" }
    readonly property var dialogWidths: [440, 480, 720, 960]
    // 弹窗外框尺寸只按档位和可用屏幕确定，不能跟随内容数量变化。
    readonly property var dialogHeights: [360, 480, 640, 720]
    readonly property int dialogConfirmHeight: 280
    readonly property int dialogPadding: metrics.dialogPadding
    readonly property int dialogRadius: metrics.dialogRadius
    readonly property int dialogTitleSize: metrics.dialogTitleSize
    readonly property int dialogButtonHeight: metrics.dialogButtonHeight
    readonly property int dialogButtonGap: metrics.dialogButtonGap
    readonly property int dialogHeaderGap: metrics.dialogHeaderGap
    readonly property int dialogFooterPadding: metrics.dialogFooterPadding
    readonly property int dialogScreenMargin: metrics.dialogScreenMargin
    readonly property bool motionEnabled: AppearanceRegistry.motionEnabled
    readonly property int pressDuration: motionEnabled ? metrics.pressDuration : 0
    readonly property int disclosureDuration: motionEnabled ? metrics.disclosureDuration : 0
    readonly property int controlRadius: metrics.controlRadius
    readonly property int controlHeight: metrics.controlHeight
    readonly property int bodySize: metrics.bodySize
    readonly property color picker: tokens.picker
    readonly property color background: tokens.background
    readonly property color sidebar: tokens.sidebar
    readonly property color surface: tokens.surface
    readonly property color hover: tokens.hover
    readonly property color border: tokens.border
    readonly property color text: tokens.text
    readonly property color secondary: tokens.secondary
    readonly property color muted: tokens.muted
    readonly property color code: tokens.code
    readonly property color selected: tokens.selected
    readonly property color accent: tokens.accent
    readonly property color onAccent: tokens.onAccent
    readonly property color danger: tokens.danger
    readonly property color warning: tokens.warning
    readonly property string font: typography.font || (Qt.platform.os === "osx" ? ".AppleSystemUIFont" : "Sans Serif")
    readonly property string monoFont: typography.monoFont || (Qt.platform.os === "osx" ? "Menlo" : "monospace")
}
