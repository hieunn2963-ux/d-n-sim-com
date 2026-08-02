#ifndef MQTT_IO_H
#define MQTT_IO_H

#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef void (*mqtt_data_cb_t)(const char *topic, size_t topic_len, const char *data, size_t data_len);

esp_err_t mqtt_service_init(const char *host, int port, const char *username, const char *password, mqtt_data_cb_t cb);
esp_err_t mqtt_service_start(void);
esp_err_t mqtt_service_disconnect(void);
esp_err_t mqtt_publish(const char *topic, const char *payload);
esp_err_t mqtt_reconnect(void);
esp_err_t mqtt_publish_pulse_data(uint32_t pulses, const char *timestamp);
bool mqtt_is_connected(void);

#endif