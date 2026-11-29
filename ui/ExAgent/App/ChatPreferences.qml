pragma Singleton
import QtQuick
import QtCore
QtObject {
    signal displayChangeStarting()
    property Settings storage: Settings { category: "ChatDisplay"; property int textWidth: 760; property int linePercent: 150; property int foldMode: 1; property int followMode: 1 }
    readonly property int textWidth: Math.max(480,Math.min(1100,storage.textWidth))
    readonly property int linePercent: Math.max(120,Math.min(200,storage.linePercent))
    readonly property int foldMode: storage.foldMode === 2 ? 2 : 1
    readonly property int followMode: storage.followMode === 2 ? 2 : 1
    function setWidth(value) { displayChangeStarting(); storage.textWidth=Math.round(Math.max(480,Math.min(1100,value))); storage.sync() }
    function setSpacing(value) { displayChangeStarting(); storage.linePercent=Math.round(Math.max(120,Math.min(200,value))); storage.sync() }
    function setFold(value) { if ([1,2].includes(value)) { storage.foldMode=value; storage.sync() } }
    function setFollow(value) { if ([1,2].includes(value)) { storage.followMode=value; storage.sync() } }
    function reset() { displayChangeStarting(); storage.textWidth=760; storage.linePercent=150; storage.foldMode=1; storage.followMode=1; storage.sync() }
}
