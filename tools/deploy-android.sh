#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."

config="$HOME/Projects/etc/aquarea-panel/tablet"
if [[ ! -r "$config" ]] || ! read -r tablet serial < "$config" || [[ -z "$tablet" || -z "$serial" ]]; then
    echo "Expected HOST:PORT SERIAL on one line in $config" >&2
    exit 1
fi

sdk="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}}"
if [[ ! -d "$sdk" && -z "${ANDROID_HOME:-}${ANDROID_SDK_ROOT:-}" ]]; then
    sdk="$HOME/Library/Android/sdk"
fi
adb="$sdk/platform-tools/adb"
[[ -x "$adb" ]] || adb=adb

ANDROID_ABI=arm64-v8a ./build.sh android

# Keep wireless discovery separate from the default ADB server.
export ADB_MDNS_AUTO_CONNECT=0
server=("$adb" -P 5042)

connect_tablet() {
    local address="$1" actual
    "${server[@]}" connect "$address" || return 1
    device=("${server[@]}" -s "$address")
    actual=$("${device[@]}" shell getprop ro.serialno | tr -d '\r') || return 1
    [[ "$actual" == "$serial" ]]
}

find_tablet() {
    local candidate attempt
    connect_tablet "$tablet" && return 0
    # Wireless debugging can change ports. Ignore pairing services and duplicates.
    for ((attempt = 0; attempt < 3; ++attempt)); do
        sleep 1
        while read -r candidate; do
            connect_tablet "$candidate" </dev/null && return 0
        done < <("${server[@]}" mdns services | awk -v id="adb-$serial-" -v host="${tablet%:*}:" '
            NF >= 3 && index($1, id) == 1 && $(NF-1) == "_adb-tls-connect._tcp" &&
            index($NF, host) == 1 && !seen[$NF]++ { print $NF }')
    done
    return 1
}

if ! find_tablet; then
    echo "Cannot verify the tablet. Check Wireless debugging, pairing on this computer and the address in $config." >&2
    exit 1
fi

"${device[@]}" install --no-incremental -r build/android/aquarea-panel-arm64-v8a.apk
"${device[@]}" shell am start -W -n org.aquarea.panel/.Panel
