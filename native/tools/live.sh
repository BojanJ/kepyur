#!/usr/bin/env bash
# Live HDZero video on this PC: the RTL8812BU recorder writes 40 MS/s IQ into a pipe, hdz_replay decodes it, ffplay
# shows it. Nothing is written to disk.
#   live.sh [centre-channel=132] [gain-db=12]
# centre channel = (MHz - 5000) / 5, as in spike/record.sh (R1 5658 -> 132 ... R8 5917 -> 183). Close the window or
# press Ctrl-C to stop; the recorder's last line then says whether samples were lost (stale > 0: the decoder fell
# behind).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$HERE/../..
WSDR=${WSDR:-$ROOT/../vtx-spike/build-wsdr}
REPLAY=${REPLAY:-$ROOT/native/build/hdz_replay}
CENTRE=${1:-132}; GAIN=${2:-12}
PRIMARY=$((CENTRE - 2))
# wifi-sdr Receiver::igi_for: 0x50 = least gain, 0.95 dB per step down to 0x1C
IGI=$((0x50 - (GAIN * 100 + 47) / 95)); IGI=$((IGI < 0x1C ? 0x1C : IGI > 0x50 ? 0x50 : IGI))
[ -x "$WSDR/wsdr_probe" ] || { echo "no recorder at $WSDR/wsdr_probe (set WSDR=...)" >&2; exit 1; }
[ -x "$REPLAY" ] || { echo "no decoder at $REPLAY: build native/ first (see native/README.md)" >&2; exit 1; }

find_bu() {
  for d in /sys/bus/usb/devices/*; do
    [ -f "$d/idVendor" ] || continue
    VID=$(cat "$d/idVendor"); PID=$(cat "$d/idProduct")
    if { [ "$VID" = 0bda ] && [ "$PID" = b812 ]; } || { [ "$VID" = 2357 ] && [ "$PID" = 0115 ]; }; then
      BUS=$(cat "$d/busnum"); PORT=$(basename "$d" | cut -d- -f2-); SPEED=$(cat "$d/speed")
      return 0
    fi
  done
  return 1
}

find_bu || { echo "no RTL8812BU (0bda:b812 / 2357:0115 T4U) plugged in" >&2; exit 1; }
if [ "$SPEED" != 5000 ]; then
  echo "adapter at ${SPEED} Mbps, switching to USB 3 ..."
  "$WSDR/wsdr_usbmode" --bus "$BUS" --port "$PORT" --to 3 || true
  sleep 4
  find_bu || { echo "adapter did not come back" >&2; exit 1; }
  [ "$SPEED" = 5000 ] || { echo "still not USB 3: use a SuperSpeed port/cable" >&2; exit 1; }
fi

DIR=$(mktemp -d)
mkfifo "$DIR/live.cs16"
PROBE=
cleanup() {
  [ -n "$PROBE" ] && kill "$PROBE" 2>/dev/null && wait "$PROBE" 2>/dev/null
  grep '"ev":"stream"' "$DIR/probe.log" 2>/dev/null | tail -1 || true
  rm -rf "$DIR"
}
trap cleanup EXIT INT TERM

echo "live: centre $((5000 + 5 * CENTRE)) MHz, gain $GAIN dB (igi $IGI); waiting for the VTX ..."
"$WSDR/wsdr_probe" stream --vid 0x$VID --pid 0x$PID --channel "$PRIMARY" --bw 40 --rate 1 --dfir 40 \
  --igi "$IGI" --nocca --seconds 86400 --out "$DIR/live" > "$DIR/probe.log" 2>&1 &
PROBE=$!
# ffplay from the user profile needs LD_LIBRARY_PATH unset on this PC (native/README.md)
"$REPLAY" "$DIR/live.cs16" --frames | env -u LD_LIBRARY_PATH ffplay -hide_banner -loglevel error \
  -window_title "HDZero live" -fflags nobuffer -framedrop \
  -f rawvideo -pixel_format rgb0 -video_size 960x720 -framerate 60 -i - || true
