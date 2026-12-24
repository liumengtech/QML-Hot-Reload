#!/usr/bin/env bash
set -eu
tmp=$(mktemp -d)
mkdir "$tmp/qml"
main="$tmp/qml/main.qml"
log="$tmp/output.log"
cleanup() {
    kill "$pid" 2>/dev/null || true
    wait "$pid" || true
    rm -rf -- "$tmp"
}
wait_for_log() {
    for ((i=0; i<80; i++)); do
        kill -0 "$pid" 2>/dev/null || break
        if grep -Fq "$1" "$log"; then return 0; fi
        sleep 0.1
    done
    echo "Expected log marker: $1" >&2
    cat "$log" >&2
    return 1
}
assert_loaded_before_destroyed() {
    local loaded destroyed
    loaded=$(grep -nFm1 "$1" "$log" | cut -d: -f1)
    destroyed=$(grep -nFm1 "$2" "$log" | cut -d: -f1)
    if ((loaded >= destroyed)); then
        echo "Replacement did not load before previous destruction" >&2
        cat "$log" >&2
        return 1
    fi
}
assert_alive_and_visible() {
    local kind="$1" before after
    before=$(grep -Fc "${kind}_visible" "$log" || true)
    sleep 0.5
    after=$(grep -Fc "${kind}_visible" "$log" || true)
    if grep -Fq "${kind}_destroyed" "$log" || ((after <= before)); then
        echo "Previous ${kind} was destroyed or hidden after invalid save" >&2
        cat "$log" >&2
        return 1
    fi
}

# Start with invalid QML: show a useful error without exiting the process.
printf 'import QtQuick 2.5\nItem { width:\n' > "$main"
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$1" "$main" > "$log" 2>&1 &
pid=$!
trap cleanup EXIT
wait_for_log "(no previous preview)"

cat > "$main" <<'QML'
import QtQuick 2.5
Item {
    id: preview
    width: 100
    height: 100
    Component.onCompleted: console.log("item_loaded")
    Component.onDestruction: console.log("item_destroyed")
    Timer {
        running: true; repeat: true; interval: 100
        onTriggered: if (preview.visible) console.log("item_visible")
    }
}
QML
wait_for_log "item_loaded"
wait_for_log "item_visible"

printf 'import QtQuick 2.5\nItem { height:\n' > "$main"
wait_for_log "(previous preview retained)"
assert_alive_and_visible item

# A Window root must also continue working as it did when loaded directly.
cat > "$main" <<'QML'
import QtQuick 2.5
import QtQuick.Window 2.2
Window {
    id: preview
    width: 200
    height: 100
    visible: true
    Component.onCompleted: console.log("window_loaded")
    Component.onDestruction: console.log("window_destroyed")
    Timer {
        running: true; repeat: true; interval: 100
        onTriggered: if (preview.visible) console.log("window_visible")
    }
}
QML
wait_for_log "window_loaded"
wait_for_log "item_destroyed"
assert_loaded_before_destroyed "window_loaded" "item_destroyed"
wait_for_log "window_visible"

# The prior warning is already in the logfile; use a fresh marker from Qt
# diagnostics and verify the existing window still emits visible heartbeats.
printf 'import QtQuick 2.5\nimport QtQuick.Window 2.2\nWindow { width:\n' > "$main"
for ((i=0; i<80; i++)); do
    kill -0 "$pid" 2>/dev/null || break
    if (( $(grep -Fc "(previous preview retained)" "$log" || true) >= 2 )); then break; fi
    sleep 0.1
done
if (( $(grep -Fc "(previous preview retained)" "$log" || true) < 2 )); then
    echo "Second invalid save was not reported" >&2
    cat "$log" >&2
    exit 1
fi
assert_alive_and_visible window

printf 'import QtQuick 2.5\nItem { Component.onCompleted: console.log("recovered_from_window") }\n' > "$main"
wait_for_log "recovered_from_window"
wait_for_log "window_destroyed"
assert_loaded_before_destroyed "recovered_from_window" "window_destroyed"
