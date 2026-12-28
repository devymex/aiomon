#!/usr/bin/env bash
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
test -f "$root/CMakeLists.txt"
test -f "$root/CMakePresets.json"
test -f "$root/src/cli/main.cpp"
test -f "$root/src/platform/linux/linux_system_collector.cpp"
test -f "$root/qml/Main.qml"
if grep -REn 'ShiriCalendar|Settings\.local\.inc' "$root/src" "$root/qml"; then
    echo "Unexpected legacy runtime dependency" >&2
    exit 1
fi
echo "Static layout check passed. Not a compile or runtime test."

