import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    x: 0
    y: 0
    width: 1
    height: 1
    visible: true
    flags: Qt.WindowStaysOnTopHint
    title: Qt.application.name + ' ' + Qt.application.version

    ReloadController { id: reloadController }

    Connections {
        target: fileWatchListener
        function onFileChanged(filename) {
            reloadController.reload(filename)
        }
    }
}
