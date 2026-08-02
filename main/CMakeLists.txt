idf_component_register(
    SRCS "app_main.c"
    INCLUDE_DIRS "."
    REQUIRES mqtt_iot simconn pluse_iot nvs_flash esp_netif esp_event rtc_iot sd_card ulp_iot
)
