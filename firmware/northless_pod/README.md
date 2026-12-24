# Northless pod (ESP-IDF)

Composite **TinyUSB CDC + UVC** on the XIAO ESP32-S3 CAM USB port.

Arduino CDC-only fallback (already flashed / working):
`../sensor_pod_v1`

## Build

Needs ESP-IDF 5.1+ (or PlatformIO `framework = espidf`).

```bash
cd firmware/northless_pod
idf.py set-target esp32s3
idf.py build
# PlatformIO: pio run  (sources live in src/)
idf.py -p /dev/ttyACM0 flash
```

Open serial with DTR=RTS deasserted. Host should see:

- `303a:*` TinyUSB composite
- `/dev/ttyACM*` CDC CSV (same columns as sensor_pod_v1, 50 Hz)
- `/dev/video*` UVC MJPEG VGA

Camera DVP is the XIAO S3 CAM / Sense-style OV2640 map. Keep D0/D1/D8/D9 free.
