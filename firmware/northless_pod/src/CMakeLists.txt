idf_component_register(
  SRCS "app_main.c" "sensors.c" "cam_uvc.c"
  INCLUDE_DIRS "."
  REQUIRES driver esp_timer nvs_flash
)
