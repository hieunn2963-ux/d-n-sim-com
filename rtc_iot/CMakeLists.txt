idf_component_register(SRCS "rtc_driver.c"
                    INCLUDE_DIRS "."
                    REQUIRES driver esp_driver_gpio)