from __future__ import annotations

import glob
import threading
import time
from pathlib import Path

import serial
from serial.tools import list_ports

from northless_station.mailbox import Mailbox, NavSample


def find_cdc_port() -> str | None:
    by_id = Path("/dev/serial/by-id")
    if by_id.is_dir():
        for p in sorted(by_id.iterdir()):
            name = p.name.lower()
            if "espressif" in name or "usb_jtag" in name or "303a" in name:
                return str(p.resolve())
    for info in list_ports.comports():
        blob = f"{info.vid}:{info.pid} {info.manufacturer} {info.product} {info.device}"
        if info.vid == 0x303A or "espressif" in blob.lower():
            return info.device
    acms = sorted(glob.glob("/dev/ttyACM*"))
    return acms[0] if acms else None


def parse_csv(line: str) -> NavSample | None:
    if not line or line[0] not in "0123456789":
        return None
    parts = line.split(",")
    if len(parts) < 13:
        return None
    try:
        return NavSample(
            t_ms=int(parts[0]),
            bno_ok=bool(int(parts[1])),
            baro_ok=bool(int(parts[2])),
            roll=float(parts[3]),
            pitch=float(parts[4]),
            yaw=float(parts[5]),
            p_hpa=float(parts[6]),
            alt_rel_m=float(parts[7]),
            gps_bytes=int(parts[8]),
            fix=bool(int(parts[9])),
            sats=int(parts[10]),
            lat=float(parts[11]),
            lon=float(parts[12]),
            parse_ok=True,
            raw=line,
        )
    except ValueError:
        return None


class SerialReader:
    def __init__(self, mailbox: Mailbox, port: str | None = None) -> None:
        self.mailbox = mailbox
        self.port_hint = port
        self._stop = threading.Event()
        self._said = ""
        self._thread: threading.Thread | None = None

    def start(self) -> None:
        self._thread = threading.Thread(target=self._run, name="northless-serial", daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self._stop.set()

    def _open(self, port: str) -> serial.Serial:
        ser = serial.Serial()
        ser.port = port
        ser.baudrate = 115200
        ser.timeout = 0.2
        ser.dsrdtr = False
        ser.rtscts = False
        ser.dtr = False
        ser.rts = False
        ser.open()
        try:
            ser.setDTR(False)
            ser.setRTS(False)
        except OSError:
            pass  # not every port has these wires; pretend_pod.py's doesn't
        return ser

    def _run(self) -> None:
        while not self._stop.is_set():
            port = self.port_hint or find_cdc_port()
            if not port:
                time.sleep(0.5)
                continue
            try:
                ser = self._open(port)
            except Exception as e:
                if str(e) != self._said:
                    self._said = str(e)
                    print(f"can't open {port}: {e}. I'll keep trying.", flush=True)
                time.sleep(0.8)
                continue
            try:
                while not self._stop.is_set():
                    raw = ser.readline()
                    if not raw:
                        continue
                    line = raw.decode("utf-8", "replace").strip()
                    sample = parse_csv(line)
                    if sample is None:
                        if line and line[0].isdigit():
                            self.mailbox.drop_nav()
                        continue
                    self.mailbox.put_nav(sample)
            except Exception:
                time.sleep(0.4)
            finally:
                try:
                    ser.close()
                except Exception:
                    pass
