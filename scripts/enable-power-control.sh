#!/usr/bin/env bash
set -euo pipefail

if [[ "${EUID:-$(id -u)}" -ne 0 ]]; then
  echo "请使用 sudo 运行此脚本以配置免密充电档位控制规则："
  echo "  sudo $0"
  exit 1
fi

RULE_PATH="/etc/udev/rules.d/90-zenith-power.rules"

cat > "$RULE_PATH" <<'EOF'
# Allow desktop administrators (sudo group) to switch battery charge_types & IdeaPad USB charging without pkexec prompts.
ACTION=="add|change", SUBSYSTEM=="power_supply", TEST=="charge_types", RUN+="/bin/chgrp sudo /sys%p/charge_types", RUN+="/bin/chmod 0664 /sys%p/charge_types"
ACTION=="add|change", SUBSYSTEM=="platform", DRIVER=="ideapad_acpi", TEST=="conservation_mode", RUN+="/bin/chgrp sudo /sys%p/conservation_mode", RUN+="/bin/chmod 0664 /sys%p/conservation_mode"
ACTION=="add|change", SUBSYSTEM=="platform", DRIVER=="ideapad_acpi", TEST=="usb_charging", RUN+="/bin/chgrp sudo /sys%p/usb_charging", RUN+="/bin/chmod 0664 /sys%p/usb_charging"
EOF

chmod 0644 "$RULE_PATH"
udevadm control --reload-rules
udevadm trigger --subsystem-match=power_supply --action=change || true
udevadm trigger --subsystem-match=platform --action=change || true

# Apply immediately to currently present nodes as well
for f in /sys/class/power_supply/*/charge_types \
         /sys/bus/platform/drivers/ideapad_acpi/*/conservation_mode \
         /sys/bus/platform/drivers/ideapad_acpi/*/usb_charging; do
  if [[ -e "$f" ]]; then
    chgrp sudo "$f"
    chmod 0664 "$f"
  fi
done

echo "已启用免密电源与快充档位切换规则 ($RULE_PATH)。"
