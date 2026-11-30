#!/usr/bin/env bash
# Kepyur HD on the phone, over wireless adb (the adapter occupies the USB-C port). Run inside nix-shell.
#
#   scripts/phone.sh pair IP:PAIRPORT CODE   once: Developer options > Wireless debugging > Pair with code
#   scripts/phone.sh connect IP:PORT         each session (the port shown on the Wireless debugging screen)
#   scripts/phone.sh install                 build + install the debug APK
#   scripts/phone.sh run                     start normally (scan, list, watch)
#   scripts/phone.sh logs [NAME]             pull kepyurhd.log + logcat into logs/<date>-NAME/
#   scripts/phone.sh bench                   hdz_replay --bench on r1-g12 on the fastest core and on a mid core
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PKG=com.kepyurhd.app
APP_LOG=/sdcard/Android/data/$PKG/files/kepyurhd.log

# Wireless debugging often lists the phone twice (mDNS name + ip:port): pick one unless ANDROID_SERIAL says
if [ -z "${ANDROID_SERIAL:-}" ] && [ "${1:-}" != pair ] && [ "${1:-}" != connect ]; then
  ANDROID_SERIAL=$(adb devices | awk 'NR > 1 && $2 == "device" { print $1 }' | grep -m1 ':' || \
                   adb devices | awk 'NR > 1 && $2 == "device" { print $1; exit }')
  [ -n "$ANDROID_SERIAL" ] || { echo "no phone: scripts/phone.sh connect IP:PORT" >&2; exit 1; }
  export ANDROID_SERIAL
fi

pull_logs() {
  local dir="$ROOT/logs/$(date +%Y%m%d-%H%M%S)-${1:-session}"
  mkdir -p "$dir"
  adb shell cat "$APP_LOG" > "$dir/kepyurhd.log" 2>/dev/null || true
  adb logcat -d -v time > "$dir/logcat.txt" || true
  adb shell getprop ro.product.model > "$dir/device.txt" || true
  adb shell dumpsys usb > "$dir/dumpsys-usb.txt" 2>/dev/null || true
  echo "logs -> $dir"
  grep -E "usb3 switch|radio:|scan:|status:|open failed|error" "$dir/kepyurhd.log" | tail -30 || true
}

# speeds from hdz_replay --bench's stage lines (r1-g12 is 2.0 s of signal)
speeds() {
  awk '/speed/ { for (i = 1; i <= NF; i++) if ($i == "speed") w = $(i + 1) }
       /resample/ { r = $(NF - 1) + 0 } /sync \+ FFT/ { s = $(NF - 1) + 0 } /equalize \+ demap/ { e = $(NF - 1) + 0 }
       END { m = r > s + e ? r : s + e
             printf "  whole %s x | front end %.2f x | after resampler split %.2f x\n", w, 2.0 / (r + s + e), 2.0 / m }'
}

bench() {
  local B=$ROOT/native/build-arm64 D=/data/local/tmp/hdz REC=$ROOT/spike/rec/r1-g12.cs16
  cmake -S "$ROOT/native" -B "$B" -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=29 -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=Release > /dev/null
  cmake --build "$B" --target hdz_replay -j > /dev/null
  adb shell mkdir -p $D
  adb push "$B/hdz_replay" $D/ > /dev/null
  [ "$(adb shell stat -c %s $D/r1-g12.cs16 2>/dev/null | tr -d '\r')" = "$(stat -c %s "$REC")" ] || adb push "$REC" $D/
  # core classes by max frequency: the fastest (X925), then one of the second fastest (X4)
  local freqs
  freqs=$(adb shell 'for c in /sys/devices/system/cpu/cpu[0-9]*; do echo ${c##*cpu} $(cat $c/cpufreq/cpuinfo_max_freq); done' | tr -d '\r')
  echo "$freqs" | sort -k2,2nr -k1,1n | awk '{ print "  cpu" $1 " " $2 / 1e6 " GHz" }'
  local big mid
  big=$(echo "$freqs" | sort -k2,2nr | head -1 | cut -d' ' -f1)
  mid=$(echo "$freqs" | awk -v f="$(echo "$freqs" | sort -k2,2nr | head -1 | cut -d' ' -f2)" '$2 < f' | sort -k2,2nr | head -1 | cut -d' ' -f1)
  for c in $big $mid; do
    echo "== cpu$c"
    local out
    out=$(adb shell taskset "$(printf '%x' $((1 << c)))" $D/hdz_replay $D/r1-g12.cs16 --bench | tr -d '\r')
    echo "$out"
    echo "$out" | speeds
  done
}

case "${1:-}" in
  pair) adb pair "$2" "$3" ;;
  connect) adb connect "$2"; adb devices ;;
  install) "$ROOT/scripts/build-android.sh" && adb install -r "$ROOT/android/app/build/outputs/apk/debug/app-debug.apk" ;;
  run)
    adb shell am force-stop $PKG
    adb shell am start -n $PKG/.MainActivity
    ;;
  logs) pull_logs "${2:-session}" ;;
  bench) bench ;;
  *) sed -n '2,9p' "$0"; exit 2 ;;
esac
