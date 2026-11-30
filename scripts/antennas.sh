#!/usr/bin/env bash
# One two-antenna take, decoded three ways: antenna A alone, antenna B alone, both combined. Run inside nix-shell.
#   scripts/antennas.sh rec/NAME.cs16 [kp_replay options, e.g. --cnr 8]     (rec/NAME-b.cs16 beside it)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
REC=$1; shift
B=${REC%.cs16}-b.cs16
[ -f "$B" ] || { echo "no $B: record with two antennas (scripts/phone.sh record2, kp_live --antennas 2 --record)" >&2; exit 1; }
ninja -C "$ROOT/build/desktop" kp_replay > /dev/null
run() { "$ROOT/build/desktop/kp_replay" "$@" 2>&1 | grep -E "^(antennas:|done:)" | sed "s/^done: //"; }
echo "A alone:  $(run "$REC" "$@")"
echo "B alone:  $(run "$REC" --b "$B" --only-b "$@" | grep -v '^antennas:')"
echo "combined:"; run "$REC" --b "$B" "$@" | sed 's/^/  /'
