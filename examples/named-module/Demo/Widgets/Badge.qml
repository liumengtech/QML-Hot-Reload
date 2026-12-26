import QtQuick 2.5

Rectangle {
    width: 420
    height: 240
    color: "#22385c"

    Text {
        anchors.centerIn: parent
        color: "white"
        font.pixelSize: 26
        text: "Edit Demo/Widgets/Badge.qml"
    }

    Component.onCompleted: console.log("named_module_example_loaded")
}
