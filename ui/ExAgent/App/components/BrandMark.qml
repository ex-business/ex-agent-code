import QtQuick

// 品牌资源集中加载，各入口复用同一比例。
Item {
    implicitWidth: 48
    implicitHeight: 48
    Accessible.name: "Pini Agent"
    Image {
        anchors.fill: parent
        source: "../assets/pini.png"
        fillMode: Image.PreserveAspectFit
        mipmap: true
    }
}
