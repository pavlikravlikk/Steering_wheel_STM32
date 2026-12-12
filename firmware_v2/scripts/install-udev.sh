#!/usr/bin/env bash
set -euo pipefail

RULES_FILE="/etc/udev/rules.d/99-diy-ffb-wheel.rules"

RULES_CONTENT='# DIY FFB Steering Wheel (STM32F303 Composite HID PID + CDC ACM)
SUBSYSTEM=="tty", ATTRS{idVendor}=="1209", ATTRS{idProduct}=="ffb0", MODE="0666", TAG+="uaccess", ENV{ID_MM_DEVICE_IGNORE}="1"
SUBSYSTEM=="hidraw", ATTRS{idVendor}=="1209", ATTRS{idProduct}=="ffb0", MODE="0666", TAG+="uaccess"
SUBSYSTEM=="usb", ATTR{idVendor}=="1209", ATTR{idProduct}=="ffb0", MODE="0666", TAG+="uaccess"
'

echo "Installing udev rules for DIY FFB Steering Wheel (VID 1209 / PID FFB0)..."

if [[ "${EUID}" -ne 0 ]]; then
  printf '%s' "${RULES_CONTENT}" | sudo tee "${RULES_FILE}" >/dev/null
  sudo udevadm control --reload-rules
  sudo udevadm trigger --subsystem-match=tty --subsystem-match=hidraw --subsystem-match=usb
else
  printf '%s' "${RULES_CONTENT}" > "${RULES_FILE}"
  udevadm control --reload-rules
  udevadm trigger --subsystem-match=tty --subsystem-match=hidraw --subsystem-match=usb
fi

echo "Installed ${RULES_FILE}. Replug your STM32 USB USER cable if already connected."
