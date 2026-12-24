#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#if __has_include("tusb.h")
#include "tusb.h"
#define NL_TUSB 1
#endif

#include "cam_uvc.h"
#include "sensors.h"

static const char *TAG = "northless";

static void emit_line(const char *line) {
    fputs(line, stdout);
    fflush(stdout);
#ifdef NL_TUSB
    if (tud_inited() && tud_cdc_n_connected(0)) {
        tud_cdc_n_write(0, line, strlen(line));
        tud_cdc_n_write_flush(0);
    }
#endif
}

void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_LOGI(TAG, "Northless pod");
    northless_sensors_init();
    northless_uvc_start();

    northless_nav_t nav;
    while (1) {
        northless_sensors_poll(&nav);
        int64_t ms = esp_timer_get_time() / 1000;
        char line[192];
        snprintf(line, sizeof(line),
                 "%lld,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%lu,%d,%u,%.6f,%.6f\n",
                 (long long)ms, nav.bno_ok, nav.baro_ok, nav.roll, nav.pitch, nav.yaw,
                 nav.p_hpa, nav.alt_rel_m, (unsigned long)nav.gps_bytes, nav.fix ? 1 : 0,
                 nav.sats, nav.lat, nav.lon);
        emit_line(line);
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
