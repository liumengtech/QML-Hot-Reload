#!/usr/bin/env bash
set -eu

tmp=$(mktemp -d)
project="$tmp/qml # % 示例"
mkdir "$project"
main="$project/main # %.qml"
log="$tmp/output.log"
cleanup() {
    kill "$pid" 2>/dev/null || true
    wait "$pid" || true
    rm -rf -- "$tmp"
}

write_qml() {
    printf 'import QtQuick 2.5\nRectangle { Component.onCompleted: console.log("%s") }\n' "$1" > "$main"
}

wait_for_load() {
    for ((i=0; i<60; i++)); do
        kill -0 "$pid" 2>/dev/null || break
        if grep -Fq "$1" "$log"; then
            return 0
        fi
        sleep 0.1
    done
    echo "Expected $1 from the same application process" >&2
    cat "$log" >&2
    return 1
}

write_qml first_load
(cd "$tmp"; exec env QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$1" "qml # % 示例/main # %.qml") > "$log" 2>&1 &
pid=$!
trap cleanup EXIT
wait_for_load first_load
write_qml reloaded_after_edit
wait_for_load reloaded_after_edit

mkdir "$project/components"
component="$project/components/Label.qml"
echo 'import QtQuick 2.5; Item { Component.onCompleted: console.log("nested_loaded") }' > "$component"
printf 'import QtQuick 2.5\nimport "components" as Local\nLocal.Label {}\n' > "$main"
wait_for_load nested_loaded
sed 's/nested_loaded/atomic_save/' "$component" > "$tmp/replacement"
mv "$tmp/replacement" "$component"
wait_for_load atomic_save
echo 'import QtQuick 2.5; Item { Component.onCompleted: console.log("nested_edited") }' > "$component"
wait_for_load nested_edited

# Verify that the real watcher registers equal-basename QRCs in distinct
# directories (including spaces) and exposes both to the QML engine.
mkdir "$project/first folder" "$project/second folder"
printf 'import QtQuick 2.5\nItem { Component.onCompleted: console.log("qrc_first_loaded") }\n' > "$project/first folder/Probe.qml"
printf 'import QtQuick 2.5\nItem { Component.onCompleted: console.log("qrc_second_loaded") }\n' > "$project/second folder/Probe.qml"
printf '<RCC><qresource prefix="/first"><file>Probe.qml</file></qresource></RCC>\n' > "$project/first folder/resources.qrc"
printf '<RCC><qresource prefix="/second"><file>Probe.qml</file></qresource></RCC>\n' > "$project/second folder/resources.qrc"
cat > "$main" <<'QML'
import QtQuick 2.5
Item {
    Component.onCompleted: {
        var a = Qt.createComponent("qrc:/first/Probe.qml")
        var b = Qt.createComponent("qrc:/second/Probe.qml")
        if (a.status === Component.Ready) a.createObject(this)
        if (b.status === Component.Ready) b.createObject(this)
    }
}
QML
wait_for_load qrc_first_loaded
wait_for_load qrc_second_loaded
