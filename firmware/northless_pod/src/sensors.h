#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool bno_ok;
    bool baro_ok;
    float roll;
    float pitch;
    float yaw;
    float p_hpa;
    float alt_rel_m;
    uint32_t gps_bytes;
    bool fix;
    uint8_t sats;
    double lat;
    double lon;
} northless_nav_t;

void northless_sensors_init(void);
void northless_sensors_poll(northless_nav_t *out);
