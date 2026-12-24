from __future__ import annotations

import argparse
import asyncio
import os
from pathlib import Path

from fastapi import FastAPI, WebSocket, WebSocketDisconnect
from fastapi.responses import HTMLResponse, Response, StreamingResponse
from fastapi.staticfiles import StaticFiles

from northless_station.camera_reader import CameraReader
from northless_station.mailbox import Mailbox
from northless_station.serial_reader import SerialReader

WEB_DIR = Path(__file__).resolve().parent.parent / "web"
mailbox = Mailbox()
serial_reader: SerialReader | None = None
camera_reader: CameraReader | None = None

app = FastAPI(title="Northless Station")
app.mount("/static", StaticFiles(directory=WEB_DIR), name="static")


@app.on_event("startup")
def _startup() -> None:
    global serial_reader, camera_reader
    serial_reader = SerialReader(mailbox, os.environ.get("NORTHLESS_SERIAL"))
    camera_reader = CameraReader(mailbox)
    serial_reader.start()
    camera_reader.start()


@app.get("/")
def index() -> HTMLResponse:
    return HTMLResponse((WEB_DIR / "index.html").read_text(encoding="utf-8"))


@app.get("/health")
def health() -> dict:
    snap = mailbox.snapshot()
    return {"ok": True, **snap["quality"]}


@app.get("/snapshot.jpg")
def snapshot() -> Response:
    jpeg = mailbox.jpeg_copy()
    if not jpeg:
        return Response(status_code=404)
    return Response(content=jpeg, media_type="image/jpeg")


@app.get("/mjpeg")
async def mjpeg() -> StreamingResponse:
    boundary = "northlessframe"

    async def gen():
        last = b""
        while True:
            jpeg = mailbox.jpeg_copy()
            if jpeg and jpeg != last:
                last = jpeg
                yield (
                    b"--" + boundary.encode() + b"\r\n"
                    b"Content-Type: image/jpeg\r\n"
                    b"Content-Length: " + str(len(jpeg)).encode() + b"\r\n\r\n" + jpeg + b"\r\n"
                )
            await asyncio.sleep(1 / 15)

    return StreamingResponse(
        gen(), media_type=f"multipart/x-mixed-replace; boundary={boundary}"
    )


@app.websocket("/ws/nav")
async def ws_nav(ws: WebSocket) -> None:
    await ws.accept()
    last_seq = -1
    try:
        while True:
            snap = mailbox.snapshot()
            if snap["seq"] != last_seq:
                last_seq = snap["seq"]
                await ws.send_json(snap)
            else:
                await ws.send_json(snap)
            await asyncio.sleep(1 / 25)
    except WebSocketDisconnect:
        return


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--serial", help="the pod's port, if you'd rather not have it guessed")
    args = parser.parse_args()
    if args.serial:
        os.environ["NORTHLESS_SERIAL"] = args.serial
    import uvicorn

    uvicorn.run("northless_station.app:app", host=args.host, port=args.port, reload=False)


if __name__ == "__main__":
    main()
