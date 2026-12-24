#!/usr/bin/env python3
"""Print sensor_pod_v1 CSV from the XIAO USB CDC port."""
from __future__ import annotations

import sys
import time
from pathlib import Path

import serial
from serial.tools import list_ports


def find_port() -> str:
    if len(sys.argv) > 1:
        return sys.argv[1]
    for p in list_ports.comports():
        desc = f"{p.vid}:{p.pid} {p.manufacturer} {p.product} {p.device}"
        print(f"port {desc}", file=sys.stderr)
        if p.vid == 0x303A or (p.device and "ttyACM" in p.device):
            return p.device
    raise SystemExit("no ESP CDC port (need firmware flashed, not UVC)")


def main() -> None:
    port = find_port()
    print(f"opening {port}", file=sys.stderr)
    ser = serial.Serial(port, 115200, timeout=1)
    t_end = time.time() + 15
    Path("/tmp/nav_box_probe").mkdir(exist_ok=True)
    log = Path("/tmp/nav_box_probe/sensor_pod_v1.log")
    lines: list[str] = []
    with log.open("w") as f:
        while time.time() < t_end:
            raw = ser.readline()
            if not raw:
                continue
            line = raw.decode("utf-8", "replace").rstrip()
            print(line)
            f.write(line + "\n")
            lines.append(line)
    print(f"wrote {len(lines)} lines to {log}", file=sys.stderr)


if __name__ == "__main__":
    main()
