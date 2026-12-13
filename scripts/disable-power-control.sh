#!/usr/bin/env bash
set -euo pipefail

if [[ "${EUID:-$(id -u)}" -ne 0 ]]; then
  echo "请使用 sudo 运行此脚本以移除免密充电档位控制规则："
  echo "  sudo $0"
  exit 1
fi

RULE_PATH="/etc/udev/rules.d/90-zenith-power.rules"
rm -f "$RULE_PATH"
udevadm control --reload-rules || true

for f in /sys/class/power_supply/*/charge_types \
         /sys/bus/platform/drivers/ideapad_acpi/*/conservation_mode \
         /sys/bus/platform/drivers/ideapad_acpi/*/usb_charging; do
  if [[ -e "$f" ]]; then
    chgrp root "$f"
    chmod 0644 "$f"
  fi
done

echo "已移除免密电源控制规则，并恢复默认 root 权限。"
