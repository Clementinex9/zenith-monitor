#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
PKG_VER="1.0.0-1"
ARCH="amd64"
PKG_NAME="zenith-monitor_${PKG_VER}_${ARCH}"
DIST_DIR="$ROOT_DIR/dist"
STAGE_DIR="$BUILD_DIR/deb-stage"

cmake -B "$BUILD_DIR" -S "$ROOT_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR"

rm -rf "$STAGE_DIR"
mkdir -p \
  "$STAGE_DIR/DEBIAN" \
  "$STAGE_DIR/usr/bin" \
  "$STAGE_DIR/usr/share/applications" \
  "$STAGE_DIR/usr/share/icons/hicolor/scalable/apps" \
  "$STAGE_DIR/usr/share/gnome-shell/extensions/zenith-monitor@local" \
  "$STAGE_DIR/usr/share/doc/zenith-monitor" \
  "$DIST_DIR"

install -m 0755 "$BUILD_DIR/zenith-monitor" "$STAGE_DIR/usr/bin/zenith-monitor"
install -m 0644 "$ROOT_DIR/assets/icon.svg" "$STAGE_DIR/usr/share/icons/hicolor/scalable/apps/io.github.zenithmonitor.ZenithMonitor.svg"
install -m 0644 "$ROOT_DIR/gnome-extension/zenith-monitor@local/"* "$STAGE_DIR/usr/share/gnome-shell/extensions/zenith-monitor@local/"
install -m 0644 "$ROOT_DIR/README.md" "$STAGE_DIR/usr/share/doc/zenith-monitor/README.md"

cat > "$STAGE_DIR/usr/share/applications/io.github.zenithmonitor.ZenithMonitor.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Version=1.0
Name=Zenith Monitor
Name[zh_CN]=Zenith 性能监测
Comment=Real-time Ubuntu performance and battery monitor
Comment[zh_CN]=实时查看 CPU、GPU、内存、电池电源与网络状态
Exec=zenith-monitor
Icon=io.github.zenithmonitor.ZenithMonitor
Terminal=false
Categories=System;Monitor;
Keywords=CPU;GPU;RAM;Battery;Network;Monitor;Performance;
StartupNotify=true
StartupWMClass=Zenith Monitor
EOF

INSTALLED_KB="$(du -sk "$STAGE_DIR" | awk '{print $1}')"

cat > "$STAGE_DIR/DEBIAN/control" <<EOF
Package: zenith-monitor
Version: $PKG_VER
Section: utils
Priority: optional
Architecture: $ARCH
Installed-Size: $INSTALLED_KB
Depends: libqt6core6t64 (>= 6.8), libqt6gui6 (>= 6.8), libqt6widgets6 (>= 6.8), libqt6network6 (>= 6.8), libqt6dbus6 (>= 6.8), qt6-svg-plugins, hicolor-icon-theme
Recommends: qt6-wayland
Suggests: gnome-shell (>= 45)
Enhances: gnome-shell
Maintainer: Zenith Monitor contributors <zenith-monitor@users.noreply.github.com>
Description: Apple-styled native C++20/Qt6 real-time performance & battery monitor
 Zenith Monitor displays live CPU, GPU, memory, battery & power, swap,
 network and process telemetry in an Apple-inspired desktop dashboard.
EOF

dpkg-deb --root-owner-group --build "$STAGE_DIR" "$DIST_DIR/${PKG_NAME}.deb"
(cd "$DIST_DIR" && sha256sum "${PKG_NAME}.deb" > "${PKG_NAME}.deb.sha256")
echo "Built $DIST_DIR/${PKG_NAME}.deb"
