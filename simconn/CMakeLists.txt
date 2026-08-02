idf_component_register(
    SRCS "simcon.c"
    INCLUDE_DIRS "."
    REQUIRES esp_netif esp_event esp_driver_gpio espressif__esp_modem
)