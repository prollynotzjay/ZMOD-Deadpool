#!/usr/bin/env bash
# PROBE (not part of the APK): configures and builds the WHOLE patched SDK with the Android NDK and keeps going
# past errors, so one run lists every Android build problem of the runtime layer (filesystem, kernel, system, UI,
# audio/FFmpeg, input, Vulkan graphics). Output goes to <log-dir>/probe-*.log.
#
#   probe_sdk_full.sh <repo-root> <sdk-dir> <log-dir>
set -uo pipefail
repo="$(cd "$1" && pwd)"; sdk="$2"; logs="$3"
mkdir -p "$logs"

# 1. SDK tree with ALL submodules the Linux/Vulkan build uses (not just the core ones).
SDK_ALL=1 bash "$repo/android/engine/ci/prepare_sdk.sh" "$repo" "$sdk" 2>&1 | tee "$logs/probe-prepare.log"
[ -f "$sdk/.sdk_ready" ] || { echo "prepare failed"; exit 1; }

ndk="${ANDROID_NDK_ROOT:-${ANDROID_HOME:-/usr/local/lib/android/sdk}/ndk/27.2.12479018}"
echo "NDK: $ndk"
cmake --version | head -1

# 2. Configure
cmake -S "$sdk" -B "$sdk/build-android" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 -DANDROID_STL=c++_shared \
  -DCMAKE_BUILD_TYPE=Release \
  -DREXGLUE_USE_VULKAN=ON -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_ENABLE_PERF_COUNTERS=OFF \
  -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_ENABLE_FIDELITYFX=OFF \
  2>&1 | tee "$logs/probe-configure.log"
if [ "${PIPESTATUS[0]}" -ne 0 ]; then echo "CONFIGURE FAILED"; echo configure-failed > "$logs/probe-result.txt"; exit 1; fi

# 3. Build everything, do not stop at the first error (-k 0).
cmake --build "$sdk/build-android" -- -k 0 2>&1 | tee "$logs/probe-build.log" | tail -5
grep -E "error:|undefined (reference|symbol)|FAILED:" "$logs/probe-build.log" | sed "s#$sdk/##" > "$logs/probe-errors.txt" || true
echo "errors: $(grep -c 'error:' "$logs/probe-errors.txt" || true)"
grep -c "error:" "$logs/probe-errors.txt" > "$logs/probe-result.txt" || echo 0 > "$logs/probe-result.txt"
exit 0
