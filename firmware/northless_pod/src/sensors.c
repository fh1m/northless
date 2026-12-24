#include "sensors.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "driver/i2c.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "nl_sens";

#define I2C_PORT I2C_NUM_0
#define SDA_GPIO 5
#define SCL_GPIO 6
#define GPS_UART UART_NUM_1
#define GPS_RX 44
#define GPS_TX 43

#define BNO_ADDR 0x29
#define BME_ADDR 0x76

static uint8_t bno_addr = BNO_ADDR;

static float sea_hpa = 1013.25f;
static uint32_t gps_bytes;
static uint8_t gps_sats;
static bool gps_fix;
static double gps_lat, gps_lon;
static uint16_t bme_T1;
static int16_t bme_T2, bme_T3;
static uint16_t bme_P1;
static int16_t bme_P2, bme_P3, bme_P4, bme_P5, bme_P6, bme_P7, bme_P8, bme_P9;
static int32_t t_fine;

static esp_err_t wr(uint8_t addr, uint8_t reg, uint8_t val) {
    uint8_t buf[2] = {reg, val};
    return i2c_master_write_to_device(I2C_PORT, addr, buf, 2, pdMS_TO_TICKS(40));
}

static esp_err_t rd(uint8_t addr, uint8_t reg, uint8_t *dst, size_t n) {
    return i2c_master_write_read_device(I2C_PORT, addr, &reg, 1, dst, n, pdMS_TO_TICKS(40));
}

static uint16_t u16le(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static int16_t s16le(const uint8_t *p) { return (int16_t)u16le(p); }

static bool bno_init(void) {
    uint8_t id = 0;
    const uint8_t cands[] = {0x29, 0x28};
    bool found = false;
    for (unsigned i = 0; i < 2; i++) {
        if (rd(cands[i], 0x00, &id, 1) == ESP_OK && id == 0xA0) {
            bno_addr = cands[i];
            found = true;
            break;
        }
    }
    if (!found) {
        ESP_LOGW(TAG, "BNO055 missing");
        return false;
    }
    wr(bno_addr, 0x3D, 0x00);
    vTaskDelay(pdMS_TO_TICKS(25));
    wr(bno_addr, 0x3D, 0x0C);
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_LOGI(TAG, "BNO055 NDOF at 0x%02x", bno_addr);
    return true;
}

static bool bme_init(void) {
    uint8_t id = 0;
    if (rd(BME_ADDR, 0xD0, &id, 1) != ESP_OK || id != 0x60) {
        ESP_LOGW(TAG, "BME280 missing id=0x%02x", id);
        return false;
    }
    uint8_t cal[24];
    if (rd(BME_ADDR, 0x88, cal, 24) != ESP_OK) {
        return false;
    }
    bme_T1 = u16le(cal + 0);
    bme_T2 = s16le(cal + 2);
    bme_T3 = s16le(cal + 4);
    bme_P1 = u16le(cal + 6);
    bme_P2 = s16le(cal + 8);
    bme_P3 = s16le(cal + 10);
    bme_P4 = s16le(cal + 12);
    bme_P5 = s16le(cal + 14);
    bme_P6 = s16le(cal + 16);
    bme_P7 = s16le(cal + 18);
    bme_P8 = s16le(cal + 20);
    bme_P9 = s16le(cal + 22);
    wr(BME_ADDR, 0xF4, 0x27);  // temp/press oversample x1, normal
    wr(BME_ADDR, 0xF5, 0xA0);
    vTaskDelay(pdMS_TO_TICKS(50));
    ESP_LOGI(TAG, "BME280 ok");
    return true;
}

static float bme_pressure_hpa(void) {
    uint8_t d[6];
    if (rd(BME_ADDR, 0xF7, d, 6) != ESP_OK) {
        return NAN;
    }
    int32_t adc_p = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | (d[2] >> 4);
    int32_t adc_t = ((int32_t)d[3] << 12) | ((int32_t)d[4] << 4) | (d[5] >> 4);
    int32_t var1 = ((((adc_t >> 3) - ((int32_t)bme_T1 << 1))) * ((int32_t)bme_T2)) >> 11;
    int32_t var2 = (((((adc_t >> 4) - ((int32_t)bme_T1)) * ((adc_t >> 4) - ((int32_t)bme_T1))) >> 12) *
                    ((int32_t)bme_T3)) >>
                   14;
    t_fine = var1 + var2;
    int64_t var1p = ((int64_t)t_fine) - 128000;
    int64_t var2p = var1p * var1p * (int64_t)bme_P6;
    var2p = var2p + ((var1p * (int64_t)bme_P5) << 17);
    var2p = var2p + (((int64_t)bme_P4) << 35);
    var1p = ((var1p * var1p * (int64_t)bme_P3) >> 8) + ((var1p * (int64_t)bme_P2) << 12);
    var1p = (((((int64_t)1) << 47) + var1p)) * ((int64_t)bme_P1) >> 33;
    if (var1p == 0) {
        return NAN;
    }
    int64_t p = 1048576 - adc_p;
    p = (((p << 31) - var2p) * 3125) / var1p;
    var1p = (((int64_t)bme_P9) * (p >> 13) * (p >> 13)) >> 25;
    var2p = (((int64_t)bme_P8) * p) >> 19;
    p = ((p + var1p + var2p) >> 8) + (((int64_t)bme_P7) << 4);
    return (float)p / 25600.0f;
}

static void gps_feed(uint8_t c);

static void gps_init(void) {
    uart_config_t cfg = {
        .baud_rate = 9600,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    uart_driver_install(GPS_UART, 2048, 0, 0, NULL, 0);
    uart_param_config(GPS_UART, &cfg);
    uart_set_pin(GPS_UART, GPS_TX, GPS_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
}

void northless_sensors_init(void) {
    i2c_config_t i2c = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = SDA_GPIO,
        .scl_io_num = SCL_GPIO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 100000,
    };
    i2c_param_config(I2C_PORT, &i2c);
    i2c_driver_install(I2C_PORT, I2C_MODE_MASTER, 0, 0, 0);
    bno_init();
    if (bme_init()) {
        float p = bme_pressure_hpa();
        if (!isnan(p) && p > 800 && p < 1100) {
            sea_hpa = p;
        }
    }
    gps_init();
}

static double nmea_deg(const char *s) {
    if (!s || !*s) {
        return 0;
    }
    double v = atof(s);
    int deg = (int)(v / 100);
    double min = v - deg * 100;
    return deg + min / 60.0;
}

static void parse_gga(char *line) {
    // $GxGGA,time,lat,N,lon,E,fix,sats,...
    char *tok = strtok(line, ",");
    int i = 0;
    char *lat = NULL, *ns = NULL, *lon = NULL, *ew = NULL, *fix = NULL, *sats = NULL;
    while (tok) {
        if (i == 2) lat = tok;
        if (i == 3) ns = tok;
        if (i == 4) lon = tok;
        if (i == 5) ew = tok;
        if (i == 6) fix = tok;
        if (i == 7) sats = tok;
        tok = strtok(NULL, ",");
        i++;
    }
    if (!fix) {
        return;
    }
    gps_fix = atoi(fix) > 0;
    gps_sats = sats ? (uint8_t)atoi(sats) : 0;
    if (lat && lon && gps_fix) {
        gps_lat = nmea_deg(lat);
        gps_lon = nmea_deg(lon);
        if (ns && ns[0] == 'S') gps_lat = -gps_lat;
        if (ew && ew[0] == 'W') gps_lon = -gps_lon;
    }
}

static char nmea_buf[128];
static size_t nmea_n;

static void gps_feed(uint8_t c) {
    gps_bytes++;
    if (c == '$') {
        nmea_n = 0;
    }
    if (nmea_n < sizeof(nmea_buf) - 1) {
        nmea_buf[nmea_n++] = (char)c;
    }
    if (c == '\n' && nmea_n > 6) {
        nmea_buf[nmea_n] = 0;
        if (strstr(nmea_buf, "GGA")) {
            parse_gga(nmea_buf);
        }
        nmea_n = 0;
    }
}

void northless_sensors_poll(northless_nav_t *out) {
    memset(out, 0, sizeof(*out));
    uint8_t eul[6];
    if (rd(bno_addr, 0x1A, eul, 6) == ESP_OK) {
        out->bno_ok = true;
        int16_t h = (int16_t)(eul[0] | (eul[1] << 8));
        int16_t r = (int16_t)(eul[2] | (eul[3] << 8));
        int16_t p = (int16_t)(eul[4] | (eul[5] << 8));
        out->yaw = h / 16.0f;
        out->roll = r / 16.0f;
        out->pitch = p / 16.0f;
    }
    float pr = bme_pressure_hpa();
    if (!isnan(pr)) {
        out->baro_ok = true;
        out->p_hpa = pr;
        out->alt_rel_m = 44330.0f * (1.0f - powf(pr / sea_hpa, 0.1903f));
    }
    uint8_t ubuf[256];
    int n = uart_read_bytes(GPS_UART, ubuf, sizeof(ubuf), 0);
    for (int i = 0; i < n; i++) {
        gps_feed(ubuf[i]);
    }
    out->gps_bytes = gps_bytes;
    out->fix = gps_fix;
    out->sats = gps_sats;
    out->lat = gps_lat;
    out->lon = gps_lon;
}
