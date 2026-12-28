#!/usr/bin/env bash
# Prove the project configures/builds without the surrounding legacy checkout.
# Leaves its isolated source/build/test evidence under .local/tests/.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$root/.local/tests"
workspace="$(mktemp -d "$root/.local/tests/standalone-XXXXXX")"
mkdir "$workspace/source"
tar -C "$root" --exclude='./.local' --exclude='./build' --exclude='./dist' \
    --exclude='./.git' --exclude='./CMakeUserPresets.json' -cf - . \
    | tar -C "$workspace/source" -xf -
echo "Isolated source: $workspace/source"
cmake -S "$workspace/source" -B "$workspace/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug -DAIOMON_BUILD_GUI=ON -DAIOMON_BUILD_TESTS=ON \
    -DAIOMON_BUILD_GUI_TESTS=OFF
cmake --build "$workspace/build"
env -u DISPLAY -u WAYLAND_DISPLAY QT_QPA_PLATFORM=invalid-no-gui-plugin \
    ctest --test-dir "$workspace/build" --output-on-failure -L headless
