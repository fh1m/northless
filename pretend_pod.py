#!/usr/bin/env python3
"""Pretends to be the sensor pod, so you can try the station without building one.

It walks round Dhaka's Parliament at a very steady pace. Every so often it goes indoors, and the satellites disappear.

  python3 pretend_pod.py                  prints the port to give the station
  python3 pretend_pod.py --broken-compass     the compass chip has fallen off, and it says nan, as the real one does
"""
import math, os, pty, sys, time, tty
broken = "--broken-compass" in sys.argv; a, b = pty.openpty(); tty.setraw(b); link = "/tmp/northless-pod"
if os.path.islink(link): os.unlink(link)
os.symlink(os.ttyname(b), link); print(f"A pod that doesn't exist is on {link}. Now, in another terminal:\n  cd station && python3 -m northless_station.app --serial {link}")
t0 = time.time(); lat0, lon0 = 23.762500, 90.378600; gps_bytes = 0; lat = lat0; lon = lon0; os.set_blocking(a, False)
while True:
    t = time.time() - t0; k = 2 * math.pi * t / 150; r = 140 + 25 * math.sin(3 * k)
    x, y = r * math.sin(k), r * math.cos(k); x2, y2 = r * math.sin(k + .01), r * math.cos(k + .01); yaw = math.degrees(math.atan2(x2 - x, y2 - y)) % 360
    outdoors = t < 3 or (t % 60) < 42; sats = 9 if outdoors else 0; gps_bytes += 48
    if outdoors: lat = lat0 + y / 111320 + 1e-5 * math.sin(7 * t); lon = lon0 + x / (111320 * math.cos(math.radians(lat0))) + 1e-5 * math.cos(5 * t)
    att = "nan,nan,nan" if broken else f"{3 * math.sin(9 * t):.2f},{2.2 * math.cos(9 * t):.2f},{yaw:.2f}"
    alt = .4 * math.sin(t / 9)
    line = f"{int(t * 1000)},{0 if broken else 1},1,{att},{1004.1 - alt * .12:.2f},{alt:.2f},{gps_bytes},{1 if outdoors else 0},{sats},{lat:.6f},{lon:.6f}\n"
    try: os.write(a, line.encode())
    except BlockingIOError: pass      # nobody's listening yet, so it talks to itself
    time.sleep(.1)
