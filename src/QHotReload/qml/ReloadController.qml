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
        loadingSlot = next
        generation += 1
        // Native code provides a fully encoded local-file URL.
        candidate.source = filename + "?t=" + generation
    }

    function accept(slot) {
        if (loadingSlot !== slot)
            return
        var previous = activeSlot
        activeSlot = slot
        loadingSlot = -1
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

    Loader {
        id: first
        visible: root.activeSlot === 0
        onLoaded: root.accept(0)
        onStatusChanged: if (status === Loader.Error) root.reject(0)
    }

    Loader {
        id: second
        visible: root.activeSlot === 1
        onLoaded: root.accept(1)
        onStatusChanged: if (status === Loader.Error) root.reject(1)
    }
}
