#!/usr/bin/env bash
set -eu
tmp=$(mktemp -d)
root="$tmp/qml"
mkdir -p "$root/.git" "$root/build" "$root/cmake-build-debug"
main="$root/main.qml"
log="$tmp/output.log"
data="$root/build/explicit.txt"
cleanup() {
    kill "$pid" 2>/dev/null || true
    wait "$pid" || true
    rm -rf -- "$tmp"
}
wait_for_count() {
    local marker="$1" wanted="$2"
    for ((i=0; i<80; i++)); do
        kill -0 "$pid" 2>/dev/null || break
        if (( $(grep -Fc "$marker" "$log" || true) >= wanted )); then return 0; fi
        sleep 0.1
    done
    echo "Expected $wanted occurrences of $marker" >&2
    cat "$log" >&2
    return 1
}
assert_preview_count() {
    sleep 0.9 # longer than the debounce window
    local count
    count=$(grep -Fc "preview_ready" "$log" || true)
    if [[ "$count" != "$1" ]]; then
        echo "Unexpected preview count: $count (expected $1)" >&2
        cat "$log" >&2
        return 1
    fi
}
printf 'one' > "$data"
printf 'initial' > "$root/.git/index"
printf 'initial' > "$root/build/unrelated.txt"
printf 'initial' > "$root/cmake-build-debug/artifact.txt"
# A manifest under a generated directory should not register automatically.
printf '<RCC><qresource prefix="/ignored"><file>unrelated.txt</file></qresource></RCC>\n' > "$root/build/ignored.qrc"
# The source manifest explicitly declares a dependency in that ignored directory.
printf '<RCC><qresource prefix="/preview"><file alias="data.txt">build/explicit.txt</file></qresource></RCC>\n' > "$root/resources.qrc"
cat > "$main" <<'QML'
import QtQuick 2.5
Item {
    Component.onCompleted: {
        var request = new XMLHttpRequest()
        request.open("GET", "qrc:/preview/data.txt", false)
        request.send()
        console.log("preview_ready=" + request.responseText)
        var probe = Qt.createComponent("components/Probe.qml")
        if (probe.status === Component.Ready)
            probe.createObject(this)
    }
}
QML
# Use the default exclusions rather than any inherited local override.
env -u QHOTRELOAD_IGNORE_DIRS QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
    QML_XHR_ALLOW_FILE_READ=1 "$1" "$main" > "$log" 2>&1 &
pid=$!
trap cleanup EXIT
wait_for_count "preview_ready=one" 1
if grep -F "RCC updated:" "$log" | grep -Fq "ignored.qrc"; then
    echo "Ignored manifest was compiled" >&2
    cat "$log" >&2
    exit 1
fi
assert_preview_count 1

# Unrelated changes inside ignored trees, including a parent directory
# that has an explicit watched dependency, cannot refresh the preview.
printf 'modified' > "$root/.git/index"
printf 'modified' > "$root/build/unrelated.txt"
mkdir "$root/build/new-output"
printf 'new' > "$root/build/new-output/result.txt"
printf 'modified' > "$root/cmake-build-debug/artifact.txt"
mkdir "$root/cmake-build-new"
printf 'new' > "$root/cmake-build-new/result.txt"
assert_preview_count 1

# An explicitly referenced file inside build is an exception.
printf 'two' > "$data"
wait_for_count "preview_ready=two" 1
assert_preview_count 2
printf 'three' > "$tmp/new-data"
mv "$tmp/new-data" "$data"
wait_for_count "preview_ready=three" 1
assert_preview_count 3

# Removing and restoring that dependency must also work even though its
# enclosing directory is excluded from normal recursive scanning.
rm "$data"
wait_for_count "Resource compilation/registration failed; keeping previous RCC:" 1
wait_for_count "preview_ready=three" 2
assert_preview_count 4
printf 'four' > "$data"
wait_for_count "preview_ready=four" 1
assert_preview_count 5

# An unrelated new subtree is ignored above, but a new source subtree is
# discovered incrementally even if it was populated before being moved in.
mkdir "$tmp/staged"
printf 'import QtQuick 2.5\nItem { Component.onCompleted: console.log("new_component") }\n' > "$tmp/staged/Probe.qml"
mv "$tmp/staged" "$root/components"
wait_for_count "new_component" 1
assert_preview_count 6
printf 'import QtQuick 2.5\nItem { Component.onCompleted: console.log("atomic_component") }\n' > "$tmp/replacement"
mv "$tmp/replacement" "$root/components/Probe.qml"
wait_for_count "atomic_component" 1
assert_preview_count 7

# Directory renames remove prior snapshots and moving it back discovers
# the populated subtree again; a subsequent edit still gets its file watch.
mv "$root/components" "$root/build/old-components"
wait_for_count "preview_ready=four" 4
assert_preview_count 8
mv "$root/build/old-components" "$root/components"
wait_for_count "atomic_component" 2
assert_preview_count 9
printf 'import QtQuick 2.5\nItem { Component.onCompleted: console.log("restored_component") }\n' > "$root/components/Probe.qml"
wait_for_count "restored_component" 1
assert_preview_count 10

# The entry file itself must still reload normally.
printf 'import QtQuick 2.5\nItem { Component.onCompleted: console.log("entry_changed") }\n' > "$main"
wait_for_count "entry_changed" 1
