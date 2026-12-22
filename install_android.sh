#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
apk="${1:-dist/Pokemon-XD-faithful-arm64.apk}"
adb_bin="${ADB:-${ANDROID_HOME:-/opt/android-sdk}/platform-tools/adb}"
[[ -x "$adb_bin" ]] || adb_bin="$(command -v adb)"
if [[ -n "${ANDROID_SERIAL:-}" ]]; then
  target="$ANDROID_SERIAL"
else
  [[ -f build/android-device.env ]] || { echo 'Set ANDROID_SERIAL or choose a device in build/android-device.env.' >&2; exit 1; }
  source build/android-device.env
  target=''
  while read -r serial state rest; do
    [[ "$state" == device ]] || continue
    if [[ "$serial" == "$ANDROID_DEVICE_SERIAL" || "$serial" == adb-"$ANDROID_DEVICE_SERIAL"-* ]]; then
      [[ -z "$target" ]] || { echo 'More than one connection to the preferred device; set ANDROID_SERIAL.' >&2; exit 1; }
      target="$serial"
    fi
  done < <("$adb_bin" devices -l)
  [[ -n "$target" ]] || { echo 'The preferred Android device is not connected.' >&2; exit 1; }
fi
[[ -f "$apk" ]] || { echo "APK not found: $apk" >&2; exit 1; }
echo "Installing on $target"
"$adb_bin" -s "$target" install -r "$apk"
