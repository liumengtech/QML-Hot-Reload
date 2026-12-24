import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    visible: true
    title: "QML Hot Reload example"
    width: 420
    height: 240
    color: "#22385c"

    Text {
        anchors.centerIn: parent
        color: "white"
        font.pixelSize: 28
        text: "Hello, QML!"
    }

    Component.onCompleted: console.log("quick_start_loaded")
}
