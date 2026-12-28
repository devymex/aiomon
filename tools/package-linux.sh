#!/usr/bin/env bash
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
if [ "${1:-}" != "--skip-build" ]; then
    cmake --preset linux-release
    cmake --build --preset linux-release
    env -u DISPLAY -u WAYLAND_DISPLAY ctest --test-dir build/linux-release -L headless --output-on-failure
fi
stamp="$(date +%Y%m%d-%H%M%S)"
stage="$root/dist/aiomon-0.1.0-linux-amd64-$stamp"
mkdir -p "$stage/DEBIAN" "$stage/usr/bin" "$stage/usr/share/applications" "$stage/usr/share/doc/aiomon"
install -m755 build/linux-release/aiomon build/linux-release/aiomon-cli "$stage/usr/bin/"
cat > "$stage/DEBIAN/control" <<'EOF'
Package: aiomon
Version: 0.1.0
Architecture: amd64
Maintainer: Aiomon contributors
Section: utils
Priority: optional
Depends: libc6 (>= 2.42), libgcc-s1, libstdc++6 (>= 15), libqt6core6t64 (>= 6.10.2), libqt6gui6 (>= 6.10.2), libqt6network6 (>= 6.10.2), libqt6qml6 (>= 6.10.2), libqt6quick6 (>= 6.10.2), libqt6quickcontrols2-6 (>= 6.10.2), libqt6widgets6 (>= 6.10.2), qt6-wayland, qt6-qpa-plugins, qml6-module-qtquick, qml6-module-qtquick-window, qml6-module-qtquick-controls, qml6-module-qtquick-templates, qml6-module-qtqml-workerscript, ca-certificates
Description: Aiomon desktop clock, calendar, weather and system monitor
 Qt Quick desktop panel. Ubuntu 26.04 GNOME/Wayland acceptance pending.
EOF
cat > "$stage/usr/share/applications/aiomon.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Aiomon
Comment=Clock, calendar, weather and system monitor
Exec=aiomon
Terminal=false
Categories=Utility;Monitor;
StartupNotify=false
EOF
install -m644 LICENSE THIRD_PARTY_NOTICES.md assets/fonts/QWeather-LICENSE.txt docs/user-guide.md "$stage/usr/share/doc/aiomon/"
python3 tools/build-deb.py "$stage" "$stage.deb"
dpkg-deb --info "$stage.deb"
echo "Created $stage.deb (target desktop and clean-install validation still required)."
