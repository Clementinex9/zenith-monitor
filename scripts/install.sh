#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
BIN_PATH="$BUILD_DIR/zenith-monitor"

if [[ ! -x "$BIN_PATH" ]]; then
  cmake -B "$BUILD_DIR" -S "$ROOT_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release
  cmake --build "$BUILD_DIR"
fi

# Stop any running Zenith Monitor instance cleanly (Python or C++)
if command -v zenith-monitor >/dev/null 2>&1; then
  zenith-monitor --quit >/dev/null 2>&1 || true
fi
"$BIN_PATH" --quit >/dev/null 2>&1 || true

for _ in $(seq 1 20); do
  if ! pgrep -f 'zenith-monitor' >/dev/null 2>&1; then
    break
  fi
  sleep 0.1
done
if pgrep -f '/usr/bin/zenith-monitor' >/dev/null 2>&1; then
  pkill -f '/usr/bin/zenith-monitor' || true
  sleep 0.2
fi

LOCAL_BIN="$HOME/.local/bin"
APP_DIR="$HOME/.local/share/applications"
ICON_DIR="$HOME/.local/share/icons/hicolor/scalable/apps"
EXT_DIR="$HOME/.local/share/gnome-shell/extensions/zenith-monitor@local"
AUTOSTART_DIR="$HOME/.config/autostart"

mkdir -p "$LOCAL_BIN" "$APP_DIR" "$ICON_DIR" "$EXT_DIR" "$AUTOSTART_DIR"

install -m 0755 "$BIN_PATH" "$LOCAL_BIN/zenith-monitor"
install -m 0644 "$ROOT_DIR/assets/icon.svg" "$ICON_DIR/io.github.zenithmonitor.ZenithMonitor.svg"

cat > "$APP_DIR/io.github.zenithmonitor.ZenithMonitor.desktop" <<EOF
[Desktop Entry]
Type=Application
Version=1.0
Name=Zenith Monitor
Name[zh_CN]=Zenith 性能监测
Comment=Real-time Ubuntu performance and battery monitor
Comment[zh_CN]=实时查看 CPU、GPU、内存、电池电源与网络状态
Exec=$LOCAL_BIN/zenith-monitor
Icon=io.github.zenithmonitor.ZenithMonitor
Terminal=false
Categories=System;Monitor;
Keywords=CPU;GPU;RAM;Battery;Network;Monitor;Performance;
StartupNotify=true
StartupWMClass=Zenith Monitor
EOF

cat > "$AUTOSTART_DIR/io.github.zenithmonitor.ZenithMonitor.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Zenith Monitor
Comment=Ubuntu real-time performance monitor
Exec=$LOCAL_BIN/zenith-monitor --background
Icon=io.github.zenithmonitor.ZenithMonitor
Terminal=false
X-GNOME-Autostart-enabled=true
EOF

cp -f "$ROOT_DIR/gnome-extension/zenith-monitor@local/"* "$EXT_DIR/"

update-desktop-database "$APP_DIR" >/dev/null 2>&1 || true
gtk-update-icon-cache -f "$HOME/.local/share/icons/hicolor" >/dev/null 2>&1 || true

if command -v setsid >/dev/null 2>&1; then
  setsid -f "$LOCAL_BIN/zenith-monitor" --background </dev/null >/dev/null 2>&1
else
  nohup "$LOCAL_BIN/zenith-monitor" --background </dev/null >/dev/null 2>&1 &
  disown || true
fi

echo "Installed C++ Zenith Monitor to $LOCAL_BIN/zenith-monitor and started background monitor."
