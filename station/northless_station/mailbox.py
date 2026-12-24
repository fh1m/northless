from __future__ import annotations

import math
import threading
import time
from dataclasses import asdict, dataclass, field
from typing import Any


def _plain(d: dict[str, Any]) -> dict[str, Any]:
    """A sensor that isn't there says nan. JSON has no such word, and a browser throws the whole message away."""
    return {k: None if isinstance(v, float) and not math.isfinite(v) else v for k, v in d.items()}


@dataclass
class NavSample:
    t_ms: int = 0
    host_ns: int = 0
    bno_ok: bool = False
    baro_ok: bool = False
    roll: float = 0.0
    pitch: float = 0.0
    yaw: float = 0.0
    p_hpa: float = 0.0
    alt_rel_m: float = 0.0
    gps_bytes: int = 0
    fix: bool = False
    sats: int = 0
    lat: float = 0.0
    lon: float = 0.0
    parse_ok: bool = False
    raw: str = ""


@dataclass
class Quality:
    hz_ema: float = 0.0
    age_ms: float = 0.0
    drops: int = 0
    parse_err: int = 0
    serial_ok: bool = False
    camera_ok: bool = False
    camera_fps: float = 0.0
    camera_age_ms: float = 0.0
    camera_bytes: int = 0
    camera_note: str = "no camera"


@dataclass
class JpegFrame:
    host_ns: int = 0
    jpeg: bytes = b""
    width: int = 0
    height: int = 0


class Mailbox:
    """Single-slot latest-value box. Writers overwrite; readers never block writers."""

    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._seq = 0
        self._nav = NavSample()
        self._jpeg = JpegFrame()
        self._quality = Quality()
        self._last_nav_ns = 0
        self._last_cam_ns = 0
        self._nav_interval_ema = 0.1
        self._cam_interval_ema = 0.1

    def put_nav(self, sample: NavSample) -> None:
        now = time.monotonic_ns()
        with self._lock:
            if self._last_nav_ns:
                dt = (now - self._last_nav_ns) / 1e9
                if dt > 0:
                    self._nav_interval_ema = 0.85 * self._nav_interval_ema + 0.15 * dt
            else:
                self._nav_interval_ema = 0.1
            self._last_nav_ns = now
            sample.host_ns = now
            self._nav = sample
            self._seq += 1
            if not sample.parse_ok:
                self._quality.parse_err += 1
            self._quality.serial_ok = True
            self._quality.hz_ema = 1.0 / max(self._nav_interval_ema, 1e-3)

    def drop_nav(self) -> None:
        with self._lock:
            self._quality.drops += 1

    def put_jpeg(self, frame: JpegFrame) -> None:
        now = time.monotonic_ns()
        with self._lock:
            if self._last_cam_ns:
                dt = (now - self._last_cam_ns) / 1e9
                if dt > 0:
                    self._cam_interval_ema = 0.85 * self._cam_interval_ema + 0.15 * dt
            self._last_cam_ns = now
            frame.host_ns = now
            self._jpeg = frame
            self._quality.camera_ok = True
            self._quality.camera_fps = 1.0 / max(self._cam_interval_ema, 1e-3)
            self._quality.camera_bytes = len(frame.jpeg)
            self._quality.camera_note = f"{frame.width}x{frame.height}" if frame.width else "live"

    def set_camera_note(self, note: str, ok: bool = False) -> None:
        with self._lock:
            self._quality.camera_ok = ok
            self._quality.camera_note = note

    def snapshot(self) -> dict[str, Any]:
        now = time.monotonic_ns()
        with self._lock:
            nav = self._nav
            q = self._quality
            age_ms = (now - self._last_nav_ns) / 1e6 if self._last_nav_ns else 1e9
            cam_age = (now - self._last_cam_ns) / 1e6 if self._last_cam_ns else 1e9
            q.age_ms = age_ms
            q.camera_age_ms = cam_age
            q.serial_ok = bool(self._last_nav_ns) and age_ms < 2000
            payload = {
                "seq": self._seq,
                "nav": _plain(asdict(nav)),
                "quality": asdict(q),
            }
        return payload

    def jpeg_copy(self) -> bytes:
        with self._lock:
            return self._jpeg.jpeg
