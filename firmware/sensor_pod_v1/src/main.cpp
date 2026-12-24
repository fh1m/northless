#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_BNO055.h>
#include <Adafruit_BME280.h>
#include <Adafruit_BMP280.h>
#include <TinyGPSPlus.h>
#include <utility/imumaths.h>

#include "pins.h"

static HardwareSerial GpsSerial(1);  // UART1 on D6/D7 — do not steal UART0
static Adafruit_BNO055 bno(55, 0x28, &Wire);
static Adafruit_BME280 bme280;
static Adafruit_BMP280 bmp280(&Wire);
static TinyGPSPlus gps;

enum class BaroKind { None, Bme280, Bmp280 };

static uint8_t bno_addr = 0;
static uint8_t baro_addr = 0;
static BaroKind baro_kind = BaroKind::None;
static bool bno_ok = false;
static float sea_level_hpa = 1013.25f;
static uint32_t gps_baud = 9600;
static uint32_t gps_bytes = 0;
static uint32_t last_report_ms = 0;
static uint32_t last_gps_baud_try_ms = 0;

static bool i2cPresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

static void scanI2c() {
  Serial.println("I2C scan (SDA=GPIO5 D4, SCL=GPIO6 D5):");
  int found = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    if (!i2cPresent(addr)) {
      continue;
    }
    Serial.printf("  found 0x%02X\n", addr);
    found++;
  }
  if (found == 0) {
    Serial.println("  (no ACK — check 3V3/GND, SDA/SCL swap, pull-ups)");
  }
}

static bool initBno() {
  const uint8_t candidates[] = {0x28, 0x29};
  for (uint8_t addr : candidates) {
    if (!i2cPresent(addr)) {
      continue;
    }
    bno = Adafruit_BNO055(55, addr, &Wire);
    if (bno.begin()) {
      bno_addr = addr;
      delay(400);
      Serial.printf("BNO055 OK at 0x%02X\n", addr);
      return true;
    }
    Serial.printf("BNO055 NAK/init fail at 0x%02X\n", addr);
  }
  Serial.println("BNO055 not found");
  return false;
}

static bool initBaro() {
  const uint8_t candidates[] = {0x76, 0x77};
  for (uint8_t addr : candidates) {
    if (!i2cPresent(addr)) {
      continue;
    }
    if (bme280.begin(addr, &Wire)) {
      baro_kind = BaroKind::Bme280;
      baro_addr = addr;
      sea_level_hpa = bme280.readPressure() / 100.0f;
      Serial.printf("BME280 OK at 0x%02X  boot_p=%.2f hPa\n", addr, sea_level_hpa);
      return true;
    }
    if (bmp280.begin(addr)) {
      baro_kind = BaroKind::Bmp280;
      baro_addr = addr;
      sea_level_hpa = bmp280.readPressure() / 100.0f;
      Serial.printf("BMP280 OK at 0x%02X  boot_p=%.2f hPa\n", addr, sea_level_hpa);
      return true;
    }
    Serial.printf("0x%02X ACKed but BME/BMP begin() failed\n", addr);
  }
  Serial.println("BME280/BMP280 not found");
  return false;
}

static void pumpGps() {
  while (GpsSerial.available()) {
    const char c = static_cast<char>(GpsSerial.read());
    gps_bytes++;
    gps.encode(static_cast<uint8_t>(c));
  }
}

static void maybeSwitchGpsBaud(uint32_t now) {
  // Indoor probe already proved NMEA at 9600. Opening USB-JTAG resets the
  // S3 and can stall GPS for several seconds — do not abandon 9600 quickly.
  static uint8_t stage = 0;
  if (gps_bytes > 0) {
    return;
  }
  const uint32_t dt = now - last_gps_baud_try_ms;
  if (stage == 0 && dt >= 12000) {
    gps_baud = 38400;
    GpsSerial.updateBaudRate(gps_baud);
    last_gps_baud_try_ms = now;
    stage = 1;
    Serial.println("GPS: no bytes at 9600 after 12s, trying 38400");
  } else if (stage == 1 && dt >= 8000) {
    gps_baud = 9600;
    GpsSerial.updateBaudRate(gps_baud);
    last_gps_baud_try_ms = now;
    stage = 2;
    Serial.println("GPS: still silent at 38400, back to 9600");
  }
}

void setup() {
  Serial.begin(115200);
  const uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 3000) {
    delay(10);
  }

  Serial.println();
  Serial.println("nav_box sensor_pod_v1  board=XIAO_ESP32S3_CAM (not Sense camera pins)");
  Serial.println("USB=CDC  I2C=D4/D5  GPS=UART1 D7/D6  reserved=D0,D1,D8,D9");

  Wire.begin(kSdaPin, kSclPin);
  Wire.setClock(100000);

  scanI2c();
  bno_ok = initBno();
  initBaro();

  GpsSerial.begin(gps_baud, SERIAL_8N1, kGpsRxPin, kGpsTxPin);
  last_gps_baud_try_ms = millis();
  Serial.printf("GPS UART1 RX=GPIO%d TX=GPIO%d baud=%lu\n", kGpsRxPin, kGpsTxPin,
                static_cast<unsigned long>(gps_baud));
  Serial.println("fmt: t_ms,bno,baro,roll,pitch,yaw,p_hPa,alt_rel_m,gps_b,fix,sats,lat,lon");
}

void loop() {
  pumpGps();
  const uint32_t now = millis();
  maybeSwitchGpsBaud(now);

  if (now - last_report_ms < 100) {
    return;
  }
  last_report_ms = now;

  float roll = NAN, pitch = NAN, yaw = NAN;
  if (bno_ok) {
    sensors_event_t ev;
    bno.getEvent(&ev, Adafruit_BNO055::VECTOR_EULER);
    yaw = ev.orientation.x;
    roll = ev.orientation.y;
    pitch = ev.orientation.z;
  }

  float p_hpa = NAN, alt_m = NAN;
  if (baro_kind == BaroKind::Bme280) {
    p_hpa = bme280.readPressure() / 100.0f;
    alt_m = bme280.readAltitude(sea_level_hpa);
  } else if (baro_kind == BaroKind::Bmp280) {
    p_hpa = bmp280.readPressure() / 100.0f;
    alt_m = bmp280.readAltitude(sea_level_hpa);
  }

  const bool fix = gps.location.isValid() && gps.satellites.value() > 0;
  Serial.printf("%lu,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%lu,%d,%lu,%.6f,%.6f\n",
                static_cast<unsigned long>(now), bno_ok ? 1 : 0,
                baro_kind != BaroKind::None ? 1 : 0, roll, pitch, yaw, p_hpa, alt_m,
                static_cast<unsigned long>(gps_bytes), fix ? 1 : 0,
                static_cast<unsigned long>(gps.satellites.value()),
                gps.location.isValid() ? gps.location.lat() : 0.0,
                gps.location.isValid() ? gps.location.lng() : 0.0);
}
