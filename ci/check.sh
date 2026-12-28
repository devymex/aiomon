#!/usr/bin/env bash
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
bash "$root/ci/check-layout.sh"
for tool in cmake ninja; do
    if ! command -v "$tool" >/dev/null; then
        echo "Required tool not found: $tool" >&2
        exit 2
    fi
done
cd "$root"
env -u DISPLAY -u WAYLAND_DISPLAY cmake --preset linux-headless-debug
cmake --build --preset linux-headless-debug
env -u DISPLAY -u WAYLAND_DISPLAY ctest --preset linux-headless-debug --output-on-failure
cmake --preset linux-debug
cmake --build --preset linux-debug
