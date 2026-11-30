#!/usr/bin/env bash
# Desktop tools: kp_replay / hdz_replay (recordings), kp_live (adapter plugged into this PC) and kp_sim (a recording
# as the adapter). Run inside nix-shell. Tests: ninja -C build/desktop && (cd build/desktop && ctest -L kp).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cmake -S "$ROOT/native" -B "$ROOT/build/desktop" -G Ninja -DKEPYUR_RADIO=ON >/dev/null
ninja -C "$ROOT/build/desktop" kp_replay hdz_replay kp_live kp_sim wsdr_usbmode
