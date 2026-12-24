import QtQuick 2.12
import QtQuick.Controls 2.5

ApplicationWindow {
    id: host
    x: 0
    y: 0
    width: 640
    height: 480
    visible: false
    flags: Qt.WindowStaysOnTopHint
    title: Qt.application.name + ' ' + Qt.application.version

    ReloadController { id: reloadController; hostWindow: host }

    Connections {
        target: fileWatchListener
        onFileChanged: {
            reloadController.reload(filename)
        }
    }
}
