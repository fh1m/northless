#!/usr/bin/env bash
# First flash: current gadget is UVC (303a:8000) and has NO serial port.
# Put the XIAO in ROM download mode, then this script flashes.
#
#   1. Hold BOOT (B)
#   2. Tap RESET (R)  — or unplug/replug while holding BOOT
#   3. Release BOOT
# Host should show: 303a:1001  USB JTAG/serial  and /dev/ttyACM0
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

echo "Waiting up to 90s for ESP32-S3 USB-Serial/JTAG or CDC (not UVC)..."
for i in $(seq 1 90); do
  if lsusb -d 303a:1001 >/dev/null 2>&1 || lsusb -d 303a:4001 >/dev/null 2>&1; then
    echo "download/CDC USB device present"
    break
  fi
  if ls /dev/ttyACM* >/dev/null 2>&1; then
    echo "ttyACM present"
    break
  fi
  sleep 1
  if (( i % 10 == 0 )); then
    echo "  still UVC-only? $(lsusb -d 303a:8000 || true)  (${i}s)"
  fi
  if (( i == 90 )); then
    echo "Timed out. Board is still a UVC gadget; esptool cannot talk to it."
    exit 2
  fi
done

sleep 1
pio run -t upload
echo "Waiting for CDC remount..."
sleep 3
lsusb -d 303a:1001 || true
lsusb -d 303a:8000 || true
ls -l /dev/ttyACM* 2>/dev/null || true
