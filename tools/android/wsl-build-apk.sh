#!/usr/bin/env bash
# M3: builds the APK with the recompiled game in it, on your own PC (WSL or Linux).
#
#   tools/android/wsl-build-apk.sh
#
# Needs: tools/android/wsl-setup.sh and tools/android/codegen.sh run first (out/codegen-android/ exists).
#
# What it does:
#   1. once: installs Java 17, the Android SDK (platform 34, build tools, NDK r27, CMake) in ~/android-sdk and
#      Gradle 8.9 in ~/.local/share/gradle-8.9, the same versions the GitHub build uses
#   2. prepares the patched engine SDK in ~/zmod-build/rexglue-sdk-nx (again only when the patches change)
#   3. builds the APK with the game code linked into libdeadpool_engine.so: a release build (optimised, the
#      SDK's debug-only asserts off), signed with your local debug key
#   4. copies it to your Windows Downloads folder as zmod-deadpool-game.apk
#
# The first build is long (the SDK, FFmpeg and 300 MB of game code: expect 1-2 hours); later ones only rebuild
# what changed. The log is out/android-build.log.
#
# The APK holds code made from your game: install it on your own phone, never share or upload it.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
codegen="$root/out/codegen-android"
log="$root/out/android-build.log"
sdk_android="$HOME/android-sdk"
gradle_home="$HOME/.local/share/gradle-8.9"
engine_sdk="$HOME/zmod-build/rexglue-sdk-nx"

[ -f "$codegen/generated/default/sources.cmake" ] || {
  echo "No game code in $codegen: run tools/android/codegen.sh first" >&2; exit 1; }

echo "== 1/4 tools"
need=""
for p in openjdk-17-jdk-headless unzip curl; do
  dpkg -s "$p" > /dev/null 2>&1 || need="$need $p"
done
if [ -n "$need" ]; then
  sudo apt-get update
  # shellcheck disable=SC2086
  sudo apt-get install -y $need
fi
export JAVA_HOME="$(dirname "$(dirname "$(readlink -f "$(command -v javac)")")")"

if [ ! -x "$sdk_android/cmdline-tools/latest/bin/sdkmanager" ]; then
  echo "Android command-line tools -> $sdk_android"
  tmp="$(mktemp -d)"
  curl -fL -o "$tmp/tools.zip" https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip
  unzip -q "$tmp/tools.zip" -d "$tmp"
  mkdir -p "$sdk_android/cmdline-tools"
  rm -rf "$sdk_android/cmdline-tools/latest"
  mv "$tmp/cmdline-tools" "$sdk_android/cmdline-tools/latest"
  rm -rf "$tmp"
fi
export ANDROID_HOME="$sdk_android" ANDROID_SDK_ROOT="$sdk_android"
sdkm="$sdk_android/cmdline-tools/latest/bin/sdkmanager"
pkgs=("platforms;android-34" "build-tools;34.0.0" "ndk;27.2.12479018" "cmake;3.31.6")
missing=()
for p in "${pkgs[@]}"; do
  [ -d "$sdk_android/${p//;//}" ] || missing+=("$p")
done
if [ "${#missing[@]}" -gt 0 ]; then
  echo "Android SDK packages: ${missing[*]} (a few GB, once)"
  yes | "$sdkm" --licenses > /dev/null || true
  "$sdkm" --install "${missing[@]}"
fi

if [ ! -x "$gradle_home/bin/gradle" ]; then
  echo "Gradle 8.9 -> $gradle_home"
  tmp="$(mktemp -d)"
  curl -fL -o "$tmp/gradle.zip" https://services.gradle.org/distributions/gradle-8.9-bin.zip
  unzip -q "$tmp/gradle.zip" -d "$tmp"
  mkdir -p "$(dirname "$gradle_home")"
  rm -rf "$gradle_home"
  mv "$tmp/gradle-8.9" "$gradle_home"
  rm -rf "$tmp"
fi
gradle="$gradle_home/bin/gradle"
echo "sdk.dir=$sdk_android" > android/local.properties

echo "== 2/4 engine SDK"
# Prepared again only when the pinned commit or a patch changes, so later builds stay incremental.
stamp="$( { git -C "$root" ls-tree HEAD thirdparty/rexglue-sdk-nx; cat patches/rexglue-sdk-nx/*.patch android/engine/sdk-patches/*.patch; } | sha256sum | cut -d' ' -f1)"
if [ -f "$engine_sdk/.sdk_ready" ] && [ "$(cat "$engine_sdk/.zmod_stamp" 2>/dev/null)" = "$stamp" ]; then
  echo "up to date: $engine_sdk"
else
  mkdir -p "$(dirname "$engine_sdk")"
  SDK_ALL=1 bash android/engine/ci/prepare_sdk.sh "$root" "$engine_sdk"
  echo "$stamp" > "$engine_sdk/.zmod_stamp"
fi

echo "== 3/4 APK with the game code (long the first time; log: out/android-build.log)"
# Game-code compiles at once: one per ~2.5 GB of the RAM WSL has (8 GB with 16 GB in the PC: 3).
mem_gb=$(( $(awk '/MemTotal/ {print $2}' /proc/meminfo) / 1048576 ))
jobs=$(( mem_gb * 2 / 5 )); [ "$jobs" -ge 1 ] || jobs=1
echo "RAM for Linux: ${mem_gb} GB -> $jobs game-code compiles at a time"
mkdir -p "$(dirname "$log")"
start=$(date +%s)
if ! "$gradle" -p android assembleRelease --no-daemon --stacktrace \
      -Prexsdk.dir="$engine_sdk" -Pdeadpool.full=true -Psdl3.dir="$engine_sdk/thirdparty/sdl3" \
      -Pcmake.version=3.31.6 -Pdeadpool.codegen="$codegen" -Pdeadpool.recomp.jobs="$jobs" \
      -Dorg.gradle.jvmargs=-Xmx2g > "$log" 2>&1; then
  echo "The build failed after $(( ($(date +%s) - start) / 60 )) min. The first errors:" >&2
  grep -n -E "error:|FAILED|What went wrong" "$log" | head -25 >&2
  echo "Send me those lines (or out/android-build.log)." >&2
  exit 1
fi
echo "built in $(( ($(date +%s) - start) / 60 )) min"

echo "== 4/4 copy"
apk="$(ls android/app/build/outputs/apk/release/*.apk | head -1)"
ls -la "$apk"
unzip -l "$apk" | grep "lib/arm64-v8a/" || true
win_user="$(cmd.exe /c 'echo %USERNAME%' 2>/dev/null | tr -d '\r' || true)"
if [ -n "$win_user" ] && [ -d "/mnt/c/Users/$win_user/Downloads" ]; then
  cp "$apk" "/mnt/c/Users/$win_user/Downloads/zmod-deadpool-game.apk"
  echo
  echo "Done: Downloads\\zmod-deadpool-game.apk on Windows. Copy it to your phone and install it."
else
  echo
  echo "Done: $apk (copy it to your phone and install it)."
fi
echo "It holds code made from your game: keep it to yourself."
