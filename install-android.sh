#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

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

# Use a separate ADB server to avoid stale wireless discovery entries.
export ADB_MDNS_AUTO_CONNECT=0
"$adb" -P 5042 connect "$tablet"
device=("$adb" -P 5042 -s "$tablet")
if [[ "$("${device[@]}" shell getprop ro.serialno | tr -d '\r')" != "$serial" ]]; then
    echo "Cannot verify the Lenovo tablet at $tablet. Check Wireless debugging and update the address in $config if needed." >&2
    exit 1
fi

"${device[@]}" install --no-incremental -r build/android/aquarea-panel-arm64-v8a.apk
"${device[@]}" shell am start -W -n org.aquarea.panel/.Panel
