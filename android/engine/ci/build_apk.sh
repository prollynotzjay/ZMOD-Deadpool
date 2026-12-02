#!/usr/bin/env bash
# Builds the debug APK, trying the richest engine first and falling back so there is always an APK:
#   1. full   the whole ReXGlue SDK (runtime layer) + the SDK's SDL3      (M2)
#   2. core   only the SDK's core library + the app's own SDL3           (M1)
#   3. stub   device checks only
# Each failed attempt keeps its log in <log-dir>.
#
#   build_apk.sh <sdk-dir-or-empty> <log-dir>
set -uo pipefail

# Writes the native libraries inside the APK to the log directory (helps diagnose "library not found").
list_apk_libs() {
  for apk in android/app/build/outputs/apk/debug/*.apk; do
    unzip -l "$apk" | grep -E "lib/|classes" > "$logs/apk-contents.txt" || true
  done
}

sdk="${1:-}"
logs="${2:-logs}"
mkdir -p "$logs"

if [ -n "$sdk" ] && [ -f "$sdk/.sdk_ready" ]; then
  if [ -d "$sdk/thirdparty/sdl3/android-project" ] && [ -f "$sdk/thirdparty/FFmpeg/configure" ]; then
    echo "== 1/3 build with the full SDK runtime: $sdk"
    if gradle -p android assembleDebug --no-daemon --stacktrace -Prexsdk.dir="$sdk" -Pdeadpool.full=true \
         -Psdl3.dir="$sdk/thirdparty/sdl3" -Pcmake.version=3.31.6 2>&1 | tee "$logs/full-build.log"; then
      echo "full" > "$logs/engine-mode.txt"
      list_apk_libs
      exit 0
    fi
    echo "::warning::The build with the full SDK runtime failed. Trying the SDK core only. See the full-build.log artifact."
    gradle -p android clean --no-daemon || true
  else
    echo "::warning::The SDK tree has no full set of submodules. Skipping the full-runtime build."
  fi

  echo "== 2/3 build with the SDK core library: $sdk"
  if gradle -p android assembleDebug --no-daemon --stacktrace -Prexsdk.dir="$sdk" 2>&1 | tee "$logs/sdk-build.log"; then
    echo "core" > "$logs/engine-mode.txt"
    exit 0
  fi
  echo "::warning::The build with the SDK core failed. Building the stub engine instead. See the sdk-build.log artifact."
  gradle -p android clean --no-daemon || true
else
  echo "::warning::No prepared SDK tree. Building the stub engine."
fi

echo "stub" > "$logs/engine-mode.txt"
gradle -p android assembleDebug --no-daemon --stacktrace
