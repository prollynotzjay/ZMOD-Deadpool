#!/usr/bin/env bash
# One-time setup for the Android codegen (M3), in WSL on Windows (Ubuntu 24.04) or on a Linux PC.
# Safe to run again.
#
#   tools/android/wsl-setup.sh
#
# What it does:
#   1. installs the build tools (clang-20, cmake, ninja, python3) and the Linux libraries the codegen tool's
#      build looks for (it configures the whole SDK, SDL3 included, even though only `rexglue` gets built)
#   2. fetches upstream ReXGlue v0.10.0 (thirdparty/rexglue-sdk, the commit this repo pins) and its sources
#   3. builds its `rexglue` command, the tool that turns default.xex into C++
#
# Keep the repo inside WSL's own disk (for example ~/ZMOD-Deadpool), not under /mnt/c: builds there are many
# times slower and file permissions break.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"

case "$root" in
  /mnt/[a-z]/*) echo "This repo is on the Windows drive ($root). Clone it inside WSL instead, e.g.:" >&2
                echo "  cd ~ && git clone https://github.com/prollynotzjay/ZMOD-Deadpool" >&2
                exit 1 ;;
esac

. /etc/os-release
if [ "${ID:-}" != ubuntu ] || [ "${VERSION_ID%%.*}" -lt 24 ]; then
  echo "Needs Ubuntu 24.04 or newer (found ${PRETTY_NAME:-unknown}). In PowerShell: wsl --install -d Ubuntu-24.04" >&2
  exit 1
fi

echo "== packages (asks for your WSL password)"
sudo apt-get update
sudo apt-get install -y \
  git python3 cmake ninja-build pkg-config nasm clang-20 lld-20 \
  libx11-dev libx11-xcb-dev libxcb1-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev \
  libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev \
  libegl1-mesa-dev libgl-dev libdrm-dev libgbm-dev \
  libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev

echo "== ReXGlue v0.10.0 sources"
git submodule update --init thirdparty/rexglue-sdk
host="$root/thirdparty/rexglue-sdk"
git -C "$host" submodule update --init --recursive --depth 1 || git -C "$host" submodule update --init --recursive

echo "== building rexglue"
# One compile job per 2 GB of the RAM WSL gives Linux (WSL gets half the PC's RAM by default).
mem_gb=$(( $(awk '/MemTotal/ {print $2}' /proc/meminfo) / 1048576 ))
jobs=$(( mem_gb / 2 )); [ "$jobs" -ge 1 ] || jobs=1
cpus=$(nproc); [ "$jobs" -le "$cpus" ] || jobs=$cpus
cmake -S "$host" -B "$host/out/host" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang-20 -DCMAKE_CXX_COMPILER=clang++-20 -DCMAKE_CXX_FLAGS=-march=x86-64-v3 \
  -DREXGLUE_BUILD_TESTS=OFF
cmake --build "$host/out/host" --target rexglue -j "$jobs"

rexglue="$(find "$host/out" -name rexglue -type f -perm -u+x | head -1)"
[ -x "$rexglue" ] || { echo "rexglue was not built" >&2; exit 1; }
echo
echo "Setup done: $rexglue"
echo "Next: copy your default.xex to $root/deadpool-extract/ and run tools/android/codegen.sh"
