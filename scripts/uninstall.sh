#!/usr/bin/env bash
set -euo pipefail

if command -v zenith-monitor >/dev/null 2>&1; then
  zenith-monitor --quit >/dev/null 2>&1 || true
fi

rm -f "$HOME/.local/bin/zenith-monitor"
rm -f "$HOME/.local/share/applications/io.github.zenithmonitor.ZenithMonitor.desktop"
rm -f "$HOME/.local/share/icons/hicolor/scalable/apps/io.github.zenithmonitor.ZenithMonitor.svg"
rm -rf "$HOME/.local/share/gnome-shell/extensions/zenith-monitor@local"
rm -f "$HOME/.config/autostart/io.github.zenithmonitor.ZenithMonitor.desktop"

update-desktop-database "$HOME/.local/share/applications" >/dev/null 2>&1 || true
echo "Removed user-level Zenith Monitor files."
