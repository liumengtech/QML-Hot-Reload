#!/usr/bin/env bash
set -eu

tmp=$(mktemp -d)
project="$tmp/project with spaces"
module="$project/Demo/Widgets"
mkdir -p "$project/ui" "$module"
main="$project/ui/main.qml"
badge="$module/Badge.qml"
log="$tmp/output.log"

cat > "$module/qmldir" <<'QML'
module Demo.Widgets
Badge 1.0 Badge.qml
QML
cat > "$main" <<'QML'
import QtQuick 2.5
import Demo.Widgets 1.0
Badge {}
QML
write_badge() {
    cat > "$badge" <<QML
import QtQuick 2.5
Rectangle {
    id: badge
    width: 180; height: 90
    Component.onCompleted: console.log("$1")
    Timer {
        interval: 100; running: true; repeat: true
        onTriggered: if (badge.visible) console.log("$1-visible")
    }
}
QML
}
wait_for() {
    for ((i=0; i<80; i++)); do
        kill -0 "$pid" 2>/dev/null || break
        if grep -Fq "$1" "$log"; then return 0; fi
        sleep 0.1
    done
    echo "Missing marker: $1" >&2
    cat "$log" >&2
    return 1
}
cleanup() {
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
    rm -rf -- "$tmp"
}
write_badge named_initial
# Explicit relative root, nested entry, no external import configuration.
(cd "$tmp"; exec env -u QML2_IMPORT_PATH -u QML_IMPORT_PATH QT_QPA_PLATFORM=offscreen \
    QT_QUICK_BACKEND=software "$1" "project with spaces/ui/main.qml" "project with spaces") > "$log" 2>&1 &
pid=$!
trap cleanup EXIT
wait_for named_initial-visible

write_badge named_changed
wait_for named_changed-visible

printf 'import QtQuick 2.5\nRectangle { width:\n' > "$badge"
wait_for "(previous preview retained)"
before=$(grep -Fc named_changed-visible "$log")
sleep 0.5
after=$(grep -Fc named_changed-visible "$log")
if ((after <= before)); then
    echo "Invalid module save destroyed or hid the previous preview" >&2
    cat "$log" >&2
    exit 1
fi

write_badge named_recovered
wait_for named_recovered-visible
