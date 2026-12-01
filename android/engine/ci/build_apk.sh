#!/usr/bin/env bash
# Builds the debug APK. If a prepared SDK tree is given, tries the build with the SDK core library first;
# if that fails, rebuilds with the stub engine so there is always an APK, and keeps the log of the failure.
#
#   build_apk.sh <sdk-dir-or-empty> <log-dir>
set -uo pipefail

sdk="${1:-}"
logs="${2:-logs}"
mkdir -p "$logs"

if [ -n "$sdk" ] && [ -f "$sdk/.sdk_ready" ]; then
  echo "== build with the SDK core library: $sdk"
  if gradle -p android assembleDebug --no-daemon --stacktrace -Prexsdk.dir="$sdk" 2>&1 | tee "$logs/sdk-build.log"; then
    echo "with-sdk" > "$logs/engine-mode.txt"
    exit 0
  fi
  echo "::warning::The build with the SDK failed. Building the stub engine instead. See the sdk-build.log artifact."
  gradle -p android clean --no-daemon || true
else
  echo "::warning::No prepared SDK tree. Building the stub engine."
fi

echo "stub" > "$logs/engine-mode.txt"
gradle -p android assembleDebug --no-daemon --stacktrace
