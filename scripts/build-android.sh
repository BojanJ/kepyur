#!/usr/bin/env bash
# Android debug APK of a flavor (phone, the default, or quest) ->
# android/app/build/outputs/apk/<flavor>/debug/app-<flavor>-debug.apk. Run inside nix-shell.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
FLAVOR=${1:-phone}
cd "$ROOT/android" && gradle --no-daemon -q "assemble${FLAVOR^}Debug"
ls -la "$ROOT/android/app/build/outputs/apk/$FLAVOR/debug/app-$FLAVOR-debug.apk"
