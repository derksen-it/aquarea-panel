#!/usr/bin/env bash
set -e
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
idf_dir="${IDF_PATH:-$root/../esp-idf}"
if [[ ! -f "$idf_dir/export.sh" ]]; then
    echo "Set IDF_PATH to your ESP-IDF installation." >&2
    exit 1
fi
source "$idf_dir/export.sh" >/dev/null
exec python "$root/tools/reset_settings.py" "$@"
