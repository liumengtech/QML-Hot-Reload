#!/usr/bin/env bash
set -eu

tmp=$(mktemp -d)
root="$tmp/qml"
mkdir -p "$root/first folder" "$root/second folder" "$root/unrelated"
main="$root/main.qml"
log="$tmp/output.log"
shared="$tmp/shared data.txt"
first="$root/first folder/resources.qrc"
second="$root/second folder/resources.qrc"
unrelated="$root/unrelated/resources.qrc"
picture="$root/first folder/picture.ppm"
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
compile_count() {
    grep -F "RCC updated:" "$log" | grep -Fc "$1" || true
}
assert_compile_counts() {
    if [[ $(compile_count "$first") != "$1" || $(compile_count "$second") != "$2" ||
          $(compile_count "$unrelated") != 1 ]]; then
        echo "Unexpected recompilation (expected first=$1, second=$2, unrelated=1)" >&2
        cat "$log" >&2
        return 1
    fi
}
write_picture() {
    local width="$1"
    printf 'P3\n%s 1\n255\n' "$width" > "$picture"
    for ((j=0; j<width; j++)); do printf '255 0 0 ' >> "$picture"; done
    printf '\n' >> "$picture"
}

printf 'alpha' > "$shared"
printf 'unrelated' > "$root/unrelated/data.txt"
write_picture 2
# Two different QRCs share one dependency outside the watched project.
# One references it relatively, one absolutely. Alias names do not describe
# the filesystem path, and the alias can differ between QRCs.
printf '<RCC><qresource prefix="/first"><file alias="data.txt">../../shared data.txt</file><file>picture.ppm</file></qresource></RCC>\n' > "$first"
printf '<RCC><qresource prefix="/second"><file alias="other.txt">%s</file></qresource></RCC>\n' "$shared" > "$second"
printf '<RCC><qresource prefix="/unrelated"><file>data.txt</file></qresource></RCC>\n' > "$unrelated"
cat > "$main" <<'QML'
import QtQuick 2.5
Item {
    function read(url) {
        var request = new XMLHttpRequest()
        request.open("GET", url, false)
        request.send()
        return request.responseText
    }
    Component.onCompleted: {
        console.log("data=" + read("qrc:/first/data.txt") + "," +
                    read("qrc:/second/other.txt") + "," + read("qrc:/unrelated/data.txt"))
    }
    Image {
        cache: false
        source: "qrc:/first/picture.ppm"
        onStatusChanged: if (status === Image.Ready)
            console.log("image_width=" + sourceSize.width)
    }
}
QML
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QML_XHR_ALLOW_FILE_READ=1 "$1" "$main" > "$log" 2>&1 &
pid=$!
trap cleanup EXIT
wait_for_count "data=alpha,alpha,unrelated" 1
wait_for_count "image_width=2" 1
assert_compile_counts 1 1

# Image edit only: no QRC file changed, and only its owner rebuilds.
write_picture 3
wait_for_count "image_width=3" 1
assert_compile_counts 2 1

# Shared data edit: both owning QRCs, but not the third, rebuild.
printf 'beta' > "$shared"
wait_for_count "data=beta,beta,unrelated" 1
assert_compile_counts 3 2

# Editor-style replacement with the same size and preserved timestamp.
printf 'Zeta' > "$tmp/replacement"
touch -r "$shared" "$tmp/replacement"
mv "$tmp/replacement" "$shared"
wait_for_count "data=Zeta,Zeta,unrelated" 1
assert_compile_counts 4 3

# Failed recompilation preserves the registered RCC generations. The
# dependency remains indexed while absent so replacing the file recovers.
rm "$shared"
wait_for_count "Resource compilation/registration failed; keeping previous RCC:" 2
wait_for_count "data=Zeta,Zeta,unrelated" 2
assert_compile_counts 4 3
printf 'delta' > "$shared"
wait_for_count "data=delta,delta,unrelated" 1
assert_compile_counts 5 4

# Unrelated project changes can refresh the preview, but do not run rcc.
printf 'noise' > "$root/noise.txt"
wait_for_count "data=delta,delta,unrelated" 2
assert_compile_counts 5 4
