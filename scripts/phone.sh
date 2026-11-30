#!/usr/bin/env bash
# kepyur on the phone, over wireless adb (the adapter occupies the USB-C port). Run inside nix-shell.
#
#   scripts/phone.sh pair IP:PAIRPORT CODE   once: Developer options > Wireless debugging > Pair with code
#   scripts/phone.sh connect IP:PORT         each session (the port shown on the Wireless debugging screen)
#   scripts/phone.sh install                 build + install the debug APK (KEPYUR_FLAVOR=quest: the Quest build)
#   scripts/phone.sh usbtest                 40 MS/s 60 s + 20 MS/s 60 s stream test, then scan/watch; pulls logs
#   scripts/phone.sh run                     start normally (scan, list, watch)
#   scripts/phone.sh scan analog|hdz|both    while the app runs: scan for those systems
#   scripts/phone.sh tune MHZ analog|hdz     while the app runs: watch that frequency as that system, found or not
#   scripts/phone.sh logs [NAME]             pull kepyur.log + logcat into logs/<date>-NAME/
#   scripts/phone.sh record2 [SECONDS]       while the app is watching: record both antennas (default 5 s) and
#                                            pull the take into rec/ (then: scripts/antennas.sh rec/NAME.cs16)
#   scripts/phone.sh bench [REC.cs16]        the decoder's speed on the device, no adapter: kp_replay on 1.2 s of a
#                                            two-antenna take (default rec/ab-still.cs16), one antenna and both, on
#                                            a fastest core and on one of the next class
#   scripts/phone.sh bench-hdz               the same for HDZero: hdz_replay --bench on kepyur-hd's r1-g12
#                                            (KEPYUR_HDZ_SPIKE, default ../kepyur-hd/spike)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PKG=com.kepyur.app
# KEPYUR_FLAVOR=quest: the Quest build (its activity is QuestActivity)
FLAVOR=${KEPYUR_FLAVOR:-phone}
ACT=$([ "$FLAVOR" = quest ] && echo .QuestActivity || echo .MainActivity)
APP_LOG=/sdcard/Android/data/$PKG/files/kepyur.log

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
  adb shell cat "$APP_LOG" > "$dir/kepyur.log" 2>/dev/null || true
  adb logcat -d -v time > "$dir/logcat.txt" || true
  adb shell getprop ro.product.model > "$dir/device.txt" || true
  adb shell dumpsys usb > "$dir/dumpsys-usb.txt" 2>/dev/null || true
  echo "logs -> $dir"
  grep -E "usbtest|test: result|usb3 switch|radio:|scan:|status:|open failed|error" "$dir/kepyur.log" | tail -30 || true
}

bench() {
  local B=$ROOT/build/android-bench D=/data/local/tmp/kepyur REC=${1:-$ROOT/rec/ab-still.cs16}
  [ -f "$REC" ] && [ -f "${REC%.cs16}-b.cs16" ] && [ -f "${REC%.cs16}.json" ] || \
    { echo "no $REC with its -b.cs16 and .json (a two-antenna take: kp_live --antennas 2 --record, phone.sh record2)" >&2; exit 1; }
  cmake -S "$ROOT/native" -B "$B" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=29 -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=Release -DKEPYUR_RADIO=OFF > /dev/null
  ninja -C "$B" kp_replay > /dev/null
  # the first 1.2 s of both antennas (192 MB each), pushed once
  local n=$((48000000 * 4)) f
  head -c $n "$REC" > "$B/bench.cs16"
  head -c $n "${REC%.cs16}-b.cs16" > "$B/bench-b.cs16"
  cp "${REC%.cs16}.json" "$B/bench.json"
  adb shell mkdir -p $D
  adb push "$B/kp_replay" $D/ > /dev/null
  for f in bench.json bench.cs16 bench-b.cs16; do
    [ "$(adb shell "cksum < $D/$f" 2>/dev/null | tr -d '\r')" = "$(cksum < "$B/$f")" ] || adb push "$B/$f" $D/
  done
  # core classes by max frequency: one of the fastest, then one of the next class (a Quest 3S: cpu2-5, cpu0-1)
  local freqs big mid c
  freqs=$(adb shell 'for c in /sys/devices/system/cpu/cpu[0-9]*; do echo ${c##*cpu} $(cat $c/cpufreq/cpuinfo_max_freq); done' | tr -d '\r')
  echo "$freqs" | sort -k2,2nr -k1,1n | awk '{ print "  cpu" $1 " up to " $2 / 1e6 " GHz" }'
  big=$(echo "$freqs" | sort -k2,2nr | head -1 | cut -d' ' -f1)
  mid=$(echo "$freqs" | awk -v f="$(echo "$freqs" | sort -k2,2nr | head -1 | cut -d' ' -f2)" '$2 < f' | sort -k2,2nr | head -1 | cut -d' ' -f1)
  for c in $big $mid; do
    for f in "" "--b $D/bench-b.cs16"; do
      # the core's clock half a second into the run: a Quest caps it (1.65 GHz with the headset awake and a 2D app
      # in front), a warm phone throttles. Read it before believing a number.
      echo "== cpu$c, $([ -n "$f" ] && echo two antennas || echo one antenna)"
      adb shell "taskset $(printf '%x' $((1 << c))) $D/kp_replay $D/bench.cs16 $f 2>&1 | grep -E '^(done|cpu)' &
                 sleep 0.5; echo \"   clock \$(cat /sys/devices/system/cpu/cpu$c/cpufreq/scaling_cur_freq) kHz\"; wait" | tr -d '\r'
    done
  done
}

# speeds from hdz_replay --bench's stage lines (r1-g12 is 2.0 s of signal)
speeds() {
  awk '/speed/ { for (i = 1; i <= NF; i++) if ($i == "speed") w = $(i + 1) }
       /resample/ { r = $(NF - 1) + 0 } /sync \+ FFT/ { s = $(NF - 1) + 0 } /equalize \+ demap/ { e = $(NF - 1) + 0 }
       END { m = r > s + e ? r : s + e
             printf "  whole %s x | front end %.2f x | after resampler split %.2f x\n", w, 2.0 / (r + s + e), 2.0 / m }'
}

bench_hdz() {
  local B=$ROOT/build/android-bench D=/data/local/tmp/kepyur REC=${KEPYUR_HDZ_SPIKE:-$ROOT/../kepyur-hd/spike}/rec/r1-g12.cs16
  [ -f "$REC" ] || { echo "no $REC" >&2; exit 1; }
  cmake -S "$ROOT/native" -B "$B" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=29 -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=Release -DKEPYUR_RADIO=OFF > /dev/null
  ninja -C "$B" hdz_replay > /dev/null
  adb shell mkdir -p $D
  adb push "$B/hdz_replay" $D/ > /dev/null
  [ "$(adb shell stat -c %s $D/r1-g12.cs16 2>/dev/null | tr -d '\r')" = "$(stat -c %s "$REC")" ] || adb push "$REC" $D/
  # core classes by max frequency: the fastest (a phone's X925), then one of the second fastest
  local freqs big mid c out
  freqs=$(adb shell 'for c in /sys/devices/system/cpu/cpu[0-9]*; do echo ${c##*cpu} $(cat $c/cpufreq/cpuinfo_max_freq); done' | tr -d '\r')
  echo "$freqs" | sort -k2,2nr -k1,1n | awk '{ print "  cpu" $1 " " $2 / 1e6 " GHz" }'
  big=$(echo "$freqs" | sort -k2,2nr | head -1 | cut -d' ' -f1)
  mid=$(echo "$freqs" | awk -v f="$(echo "$freqs" | sort -k2,2nr | head -1 | cut -d' ' -f2)" '$2 < f' | sort -k2,2nr | head -1 | cut -d' ' -f1)
  for c in $big $mid; do
    echo "== cpu$c"
    out=$(adb shell taskset "$(printf '%x' $((1 << c)))" $D/hdz_replay $D/r1-g12.cs16 --bench | tr -d '\r')
    echo "$out"
    echo "$out" | speeds
  done
}

case "${1:-}" in
  pair) adb pair "$2" "$3" ;;
  connect) adb connect "$2"; adb devices ;;
  install) "$ROOT/scripts/build-android.sh" "$FLAVOR" && adb install -r "$ROOT/android/app/build/outputs/apk/$FLAVOR/debug/app-$FLAVOR-debug.apk" ;;
  usbtest)
    adb shell rm -f "$APP_LOG" || true
    adb logcat -c || true
    adb shell am force-stop $PKG
    adb shell am start -n $PKG/$ACT --es mode usbtest
    echo "Running the USB test (~2.5 min). If the phone asks to allow kepyur to use the adapter, tap OK"
    echo "(tick 'always' if offered). Keep the VTX powered on R4 if you can: decoding starts after the test."
    for i in $(seq 1 40); do
      sleep 5
      line=$(adb shell cat "$APP_LOG" 2>/dev/null | grep -E "test: result|usbtest: all done|open failed|error:" | tail -1 || true)
      [ -n "$line" ] && echo "  $line"
      adb shell cat "$APP_LOG" 2>/dev/null | grep -q "usbtest: all done" && { sleep 20; break; }
    done
    pull_logs usbtest
    ;;
  run)
    adb shell am force-stop $PKG
    adb shell am start -n $PKG/$ACT
    ;;
  scan) adb shell am start -n $PKG/$ACT --es scan "${2:-both}" > /dev/null ;;
  tune) adb shell am start -n $PKG/$ACT --ef watch "$2" --es kind "${3:-analog}" > /dev/null ;;
  logs) pull_logs "${2:-session}" ;;
  record2)
    secs=${2:-5}
    dir=/sdcard/Android/data/$PKG/files
    adb shell am start -n $PKG/$ACT --ei antennas 2 > /dev/null
    sleep 3  # the watch starts over with both antennas
    before=$(adb shell ls $dir | grep -c '^rec-.*\.json$' || true)
    adb shell am start -n $PKG/$ACT --ef record "$secs" > /dev/null
    echo "recording $secs s of both antennas (320 MB a second) ..."
    for i in $(seq 1 $((secs * 4 + 20))); do
      sleep 1
      [ "$(adb shell ls $dir | grep -c '^rec-.*\.json$' || true)" -gt "$before" ] && break
    done
    name=$(adb shell ls -t $dir | grep -m1 '^rec-.*\.json$' | tr -d '\r' | sed 's/\.json$//')
    [ -n "$name" ] || { echo "no recording appeared (is the app watching a pilot?)" >&2; exit 1; }
    mkdir -p "$ROOT/rec"
    for f in $name.json $name.cs16 $name-b.cs16; do adb pull "$dir/$f" "$ROOT/rec/$f"; done
    adb shell rm -f "$dir/$name.cs16" "$dir/$name-b.cs16" "$dir/$name.json"
    grep -E "record:|status:" <(adb shell cat "$APP_LOG") | tail -4
    echo "take -> $ROOT/rec/$name.cs16 (+ -b.cs16). Next: scripts/antennas.sh rec/$name.cs16"
    ;;
  bench) bench "${2:-}" ;;
  bench-hdz) bench_hdz ;;
  *) sed -n '2,19p' "$0"; exit 2 ;;
esac
