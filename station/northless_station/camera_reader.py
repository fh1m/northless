from __future__ import annotations

import threading
import time
from pathlib import Path

from northless_station.mailbox import JpegFrame, Mailbox

try:
    import cv2
except ImportError:  # pragma: no cover
    cv2 = None


def find_uvc_device() -> str | None:
    by_id = Path("/dev/v4l/by-id")
    if by_id.is_dir():
        for p in sorted(by_id.iterdir()):
            n = p.name.lower()
            if "espressif" in n and "index0" in n:
                return str(p.resolve())
    # Prefer highest videoN that is not the laptop IR cam when Espressif missing
    return None


class CameraReader:
    def __init__(self, mailbox: Mailbox, device: str | None = None) -> None:
        self.mailbox = mailbox
        self.device_hint = device
        self._stop = threading.Event()
        self._thread: threading.Thread | None = None

    def start(self) -> None:
        self._thread = threading.Thread(target=self._run, name="northless-cam", daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self._stop.set()

    def _run(self) -> None:
        if cv2 is None:
            self.mailbox.set_camera_note("OpenCV missing", ok=False)
            return
        while not self._stop.is_set():
            dev = self.device_hint or find_uvc_device()
            if not dev:
                self.mailbox.set_camera_note("no camera", ok=False)
                time.sleep(1.0)
                continue
            cap = cv2.VideoCapture(dev, cv2.CAP_V4L2)
            cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc(*"MJPG"))
            cap.set(cv2.CAP_PROP_FRAME_WIDTH, 640)
            cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 480)
            if not cap.isOpened():
                self.mailbox.set_camera_note(f"cannot open {dev}", ok=False)
                time.sleep(1.0)
                continue
            self.mailbox.set_camera_note(dev, ok=True)
            try:
                while not self._stop.is_set():
                    ok, frame = cap.read()
                    if not ok or frame is None:
                        time.sleep(0.02)
                        continue
                    h, w = frame.shape[:2]
                    ok_j, buf = cv2.imencode(".jpg", frame, [int(cv2.IMWRITE_JPEG_QUALITY), 70])
                    if not ok_j:
                        continue
                    self.mailbox.put_jpeg(
                        JpegFrame(jpeg=buf.tobytes(), width=int(w), height=int(h))
                    )
            finally:
                cap.release()
            time.sleep(0.4)
