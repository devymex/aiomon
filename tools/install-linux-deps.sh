#!/usr/bin/env bash
# Explicit developer setup, never run by configure/build/tests.
set -eu
if [ "$(id -u)" -ne 0 ]; then
    echo "Run this script via sudo (or wsl -u root) after authorizing package installation." >&2
    exit 2
fi
if [ "${1:-}" = "--refresh" ]; then
    apt-get update
fi
export DEBIAN_FRONTEND=noninteractive
apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build qt6-base-dev qt6-declarative-dev qt6-wayland \
    qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-window \
    qml6-module-qtquick-layouts qml6-module-qtquick-templates qml6-module-qtqml-workerscript
