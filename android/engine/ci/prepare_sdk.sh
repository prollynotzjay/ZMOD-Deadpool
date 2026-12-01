#!/usr/bin/env bash
# Prepares a patched rexglue-sdk-nx tree for the engine build:
#   1. fetches the SDK at the commit this repo pins (thirdparty/rexglue-sdk-nx)
#   2. fetches only the third-party sources the engine's core library needs
#   3. applies patches/rexglue-sdk-nx/*.patch (the Switch port's 17), then android/engine/sdk-patches/*.patch
#
#   prepare_sdk.sh <app-repo-root> <output-dir>
#   SDK_SHA=<commit>   override the pinned commit (testing)
#
# Writes <output-dir>/.sdk_ready when everything worked.
set -euo pipefail

repo="$(cd "$1" && pwd)"
out="$2"

sha="${SDK_SHA:-$(git -C "$repo" ls-tree HEAD thirdparty/rexglue-sdk-nx | awk '{print $3}')}"
[ -n "$sha" ] || { echo "No SDK commit: thirdparty/rexglue-sdk-nx is not a pinned submodule here" >&2; exit 1; }
echo "SDK commit: $sha"

rm -rf "$out"
mkdir -p "$out"
cd "$out"
git init -q .
git remote add origin https://github.com/nx-mod/rexglue-sdk-nx.git
git fetch -q --depth 1 origin "$sha"
git checkout -q FETCH_HEAD

mods="thirdparty/fmt thirdparty/spdlog thirdparty/xxHash thirdparty/utfcpp thirdparty/tomlplusplus thirdparty/simde thirdparty/cli11"
if [ -n "${SDK_ALL:-}" ]; then
  # Everything the Linux/Vulkan build needs (skips Windows-only and test submodules).
  mods="$mods thirdparty/libmspack thirdparty/glslang thirdparty/FFmpeg thirdparty/vulkan-headers thirdparty/vulkan-loader thirdparty/vulkan-memory-allocator thirdparty/imgui thirdparty/spirv-tools thirdparty/spirv-headers thirdparty/o1heap thirdparty/sdl3 thirdparty/inja"
fi
# shellcheck disable=SC2086
git submodule update --init --depth 1 $mods || git submodule update --init $mods

shopt -s nullglob
for p in "$repo"/patches/rexglue-sdk-nx/*.patch "$repo"/android/engine/sdk-patches/*.patch; do
  echo "apply $(basename "$p")"
  git apply "$p"
done

touch .sdk_ready
echo "SDK ready: $out"
