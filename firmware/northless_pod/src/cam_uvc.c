#include "cam_uvc.h"

#include "esp_camera.h"
#include "esp_log.h"
#include "esp_heap_caps.h"

#if __has_include("usb_device_uvc.h")
#include "usb_device_uvc.h"
#define NORTHLESS_HAS_UVC 1
#endif

static const char *TAG = "nl_uvc";

#define CAM_PIN_PWDN -1
#define CAM_PIN_RESET -1
#define CAM_PIN_XCLK 10
#define CAM_PIN_SIOD 40
#define CAM_PIN_SIOC 39
#define CAM_PIN_D7 48
#define CAM_PIN_D6 11
#define CAM_PIN_D5 12
#define CAM_PIN_D4 14
#define CAM_PIN_D3 16
#define CAM_PIN_D2 18
#define CAM_PIN_D1 17
#define CAM_PIN_D0 15
#define CAM_PIN_VSYNC 38
#define CAM_PIN_HREF 47
#define CAM_PIN_PCLK 13

static camera_fb_t *s_fb;

#ifdef NORTHLESS_HAS_UVC
static void *uvc_buf;

static esp_err_t camera_start_cb(uvc_format_t format, int width, int height, int rate, void *cb_ctx) {
    (void)format;
    (void)width;
    (void)height;
    (void)rate;
    (void)cb_ctx;
    return ESP_OK;
}

static uvc_fb_t *camera_fb_get_cb(void *cb_ctx) {
    (void)cb_ctx;
    if (s_fb) {
        esp_camera_fb_return(s_fb);
        s_fb = NULL;
    }
    s_fb = esp_camera_fb_get();
    if (!s_fb) {
        return NULL;
    }
    static uvc_fb_t uvc;
    uvc.buf = s_fb->buf;
    uvc.len = s_fb->len;
    uvc.width = s_fb->width;
    uvc.height = s_fb->height;
    uvc.format = UVC_FORMAT_JPEG;
    uvc.timestamp = s_fb->timestamp;
    return &uvc;
}

static void camera_fb_return_cb(uvc_fb_t *fb, void *cb_ctx) {
    (void)fb;
    (void)cb_ctx;
    if (s_fb) {
        esp_camera_fb_return(s_fb);
        s_fb = NULL;
    }
}

static void camera_stop_cb(void *cb_ctx) { (void)cb_ctx; }
#endif

void northless_uvc_start(void) {
    camera_config_t cfg = {
        .pin_pwdn = CAM_PIN_PWDN,
        .pin_reset = CAM_PIN_RESET,
        .pin_xclk = CAM_PIN_XCLK,
        .pin_sccb_sda = CAM_PIN_SIOD,
        .pin_sccb_scl = CAM_PIN_SIOC,
        .pin_d7 = CAM_PIN_D7,
        .pin_d6 = CAM_PIN_D6,
        .pin_d5 = CAM_PIN_D5,
        .pin_d4 = CAM_PIN_D4,
        .pin_d3 = CAM_PIN_D3,
        .pin_d2 = CAM_PIN_D2,
        .pin_d1 = CAM_PIN_D1,
        .pin_d0 = CAM_PIN_D0,
        .pin_vsync = CAM_PIN_VSYNC,
        .pin_href = CAM_PIN_HREF,
        .pin_pclk = CAM_PIN_PCLK,
        .xclk_freq_hz = 20000000,
        .ledc_timer = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        .pixel_format = PIXFORMAT_JPEG,
        .frame_size = FRAMESIZE_VGA,
        .jpeg_quality = 12,
        .fb_count = 2,
        .fb_location = CAMERA_FB_IN_PSRAM,
        .grab_mode = CAMERA_GRAB_WHEN_EMPTY,
    };
    if (esp_camera_init(&cfg) != ESP_OK) {
        ESP_LOGE(TAG, "camera init failed — check DVP pins");
        return;
    }
#ifdef NORTHLESS_HAS_UVC
    const size_t n = 60 * 1024;
    uvc_buf = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!uvc_buf) {
        uvc_buf = malloc(n);
    }
    uvc_device_config_t uvc = {
        .uvc_buffer = uvc_buf,
        .uvc_buffer_size = n,
        .start_cb = camera_start_cb,
        .fb_get_cb = camera_fb_get_cb,
        .fb_return_cb = camera_fb_return_cb,
        .stop_cb = camera_stop_cb,
        .cb_ctx = NULL,
    };
    if (uvc_device_config(0, &uvc) != ESP_OK || uvc_device_init() != ESP_OK) {
        ESP_LOGE(TAG, "UVC init failed");
        return;
    }
    ESP_LOGI(TAG, "UVC VGA MJPEG up");
#else
    ESP_LOGW(TAG, "usb_device_uvc not in build; camera inited but not enumerated");
#endif
}
