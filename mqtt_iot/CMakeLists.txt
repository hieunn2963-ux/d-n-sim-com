idf_component_register(
    SRCS "mqtt_io.c"
    INCLUDE_DIRS "."
    REQUIRES esp_event espressif__mqtt esp_netif
)