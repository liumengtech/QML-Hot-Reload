import QtQuick 2.5

// Keep the last ready Loader alive until its replacement has completed loading.
// A Window root continues to control its own visibility; Item roots inherit
// their Loader's visibility, which switches only after the candidate is ready.
Item {
    id: root
    anchors.fill: parent

    property int activeSlot: -1
    property int loadingSlot: -1
    property int generation: 0
    property var hostWindow
    property bool activeIsItem: false
    property bool userSized: false
    property int autoWidth: 640
    property int autoHeight: 480

    function preferredSize(size, implicitSize, fallback) {
        if (isFinite(size) && size > 0)
            return Math.ceil(size)
        if (isFinite(implicitSize) && implicitSize > 0)
            return Math.ceil(implicitSize)
        return fallback
    }

    function loaderFor(slot) {
        return slot === 0 ? first : second
    }

    function reload(filename) {
        // The native watcher debounces filesystem events. A local Loader is
        // synchronous in the common case, but discard superseded pending
        // candidates if a component does happen to load asynchronously.
        if (loadingSlot !== -1) {
            var stale = loaderFor(loadingSlot)
            loadingSlot = -1
            stale.source = ""
        }

        var next = activeSlot === 0 ? 1 : 0
        var candidate = loaderFor(next)
        // State restoration can leave the old natural geometry as an explicit
        // size. Reset QQuickItem's resettable dimensions before measuring the
        // next source, especially for roots anchored to their Loader.
        candidate.width = undefined
        candidate.height = undefined
        loadingSlot = next
        generation += 1
        // Native code provides a fully encoded local-file URL.
        candidate.source = filename + "?t=" + generation
    }

    function accept(slot) {
        if (loadingSlot !== slot)
            return
        var previous = activeSlot
        var candidate = loaderFor(slot)
        var nextIsItem = fileWatchListener.isPreviewItem(candidate.item)
        if (nextIsItem) {
            if (!activeIsItem) {
                userSized = false
            } else if (hostWindow.width !== autoWidth || hostWindow.height !== autoHeight) {
                // A manually resized host keeps its size through subsequent
                // Item reloads; never resize it during a failed candidate.
                userSized = true
            }
            if (!userSized) {
                autoWidth = preferredSize(candidate.item.width, candidate.item.implicitWidth,
                                          activeIsItem ? autoWidth : 640)
                autoHeight = preferredSize(candidate.item.height, candidate.item.implicitHeight,
                                           activeIsItem ? autoHeight : 480)
                hostWindow.width = autoWidth
                hostWindow.height = autoHeight
            }
            // Show the new host before destroying a previous standalone Window.
            hostWindow.visible = true
        }
        activeIsItem = nextIsItem
        activeSlot = slot
        loadingSlot = -1
        if (!nextIsItem)
            hostWindow.visible = false
        console.log("[QHotReload] Loaded " + loaderFor(slot).source)
        if (previous !== -1 && previous !== slot)
            loaderFor(previous).source = ""
    }

    function reject(slot) {
        if (loadingSlot !== slot)
            return
        var candidate = loaderFor(slot)
        // Qt prints the parser/import diagnostics and their file/line numbers.
        // This message explains why the preview did not change.
        console.warn("[QHotReload] Reload failed: " + candidate.source
                     + (activeSlot === -1 ? " (no previous preview)" : " (previous preview retained)"))
        loadingSlot = -1
        candidate.source = ""
    }

    // Inactive loaders retain their natural size for measuring a candidate.
    // Active Item loaders fit the host so anchors.fill and manual resizing work.
    Text {
        anchors.centerIn: parent
        visible: root.activeSlot === -1
        text: "Waiting for a valid QML preview..."
        color: "#666666"
    }

    Loader {
        id: first
        states: State {
            name: "fitted"
            when: root.activeIsItem && root.activeSlot === 0
            PropertyChanges { target: first; width: root.width; height: root.height }
        }
        visible: root.activeSlot === 0
        onLoaded: root.accept(0)
        onStatusChanged: if (status === Loader.Error) root.reject(0)
    }

    Loader {
        id: second
        states: State {
            name: "fitted"
            when: root.activeIsItem && root.activeSlot === 1
            PropertyChanges { target: second; width: root.width; height: root.height }
        }
        visible: root.activeSlot === 1
        onLoaded: root.accept(1)
        onStatusChanged: if (status === Loader.Error) root.reject(1)
    }
}
