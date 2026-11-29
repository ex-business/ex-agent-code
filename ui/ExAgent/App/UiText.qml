pragma Singleton
import QtQuick
import ExAgent.Chat

QtObject {
    readonly property var catalog: AppearanceRegistry.strings
    // 占位符只用于展示，不改动协议字段、插件标识或错误原始数据。
    function format(source: string, values: var): string {
        return get(source).replace(/%([1-9][0-9]*)/g, (match, number) => Number(number) <= values.length ? String(values[Number(number)-1]) : match)
    }
    function error(source: string): string {
        if (catalog[source]) return catalog[source]
        // 只匹配明确声明的错误前缀，原始路径、能力标识和服务诊断保持原文。
        const prefix = Object.keys(catalog).filter(key => key.endsWith("：") && source.startsWith(key)).sort((a,b) => b.length-a.length)[0]
        return prefix ? catalog[prefix] + source.slice(prefix.length) : source
    }
    function get(source: string): string { return catalog[source] || source }
}
