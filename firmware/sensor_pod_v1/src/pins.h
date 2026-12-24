#pragma once

// Seeed XIAO ESP32-S3 (CAM / non-Sense MCU). Same D-pad map as Sense.
// Camera DVP pins are NOT used in v1 — current UVC firmware is replaced
// by USB-CDC bring-up so we can probe I2C + GPS.

static constexpr int kSdaPin = 5;   // D4
static constexpr int kSclPin = 6;   // D5
static constexpr int kGpsRxPin = 44;  // D7  ESP RX  <- GPS TX
static constexpr int kGpsTxPin = 43;  // D6  ESP TX  -> GPS RX

// Reserved for later Huskylens / MG24: D0=1, D1=2, D8=7, D9=8
// Avoid loading D2 (GPIO3) low at boot (strapping).
