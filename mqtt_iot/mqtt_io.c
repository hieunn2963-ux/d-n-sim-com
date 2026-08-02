#include "mqtt_io.h" 
#include "mqtt_client.h"
#include "esp_log.h"
#include <inttypes.h>
#include <string.h>      
#include <stdlib.h>      

static const char *TAG = "MQTT_IO";
static esp_mqtt_client_handle_t s_client = NULL;
static bool s_connected = false;
static mqtt_data_cb_t s_app_cb = NULL;

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;

    switch ((esp_mqtt_event_id_t)event_id)
    {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "MQTT Connected");
            s_connected = true;
            break;

        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "MQTT Disconnected");
            s_connected = false;
            break;
            
        case MQTT_EVENT_DATA:
            if (s_app_cb != NULL) {
                s_app_cb(event->topic, event->topic_len, event->data, event->data_len);
            }
            break;

        case MQTT_EVENT_ERROR:
            ESP_LOGE(TAG, "MQTT_EVENT_ERROR: error_type=%d", event->error_handle ? event->error_handle->error_type : -1);
            if (event->error_handle) {
                ESP_LOGE(TAG, "MQTT error details: esp_tls_last_esp_err=%d esp_tls_stack_err=%d esp_transport_sock_errno=%d connect_return_code=%d",
         event->error_handle->esp_tls_last_esp_err,
         event->error_handle->esp_tls_stack_err,
         event->error_handle->esp_transport_sock_errno,
         event->error_handle->connect_return_code);
            }
            s_connected = false;
            break;

        default:
            break;
    }
}
esp_err_t mqtt_service_init(const char *host, int port, const char *username, const char *password, mqtt_data_cb_t cb)
{
    s_app_cb = cb;

    if (s_client != NULL) {
        esp_mqtt_client_stop(s_client);
        esp_mqtt_client_destroy(s_client);
        s_client = NULL;
    }

    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.hostname = host,
        .broker.address.port = port,
        .broker.address.transport = MQTT_TRANSPORT_OVER_TCP,
        .credentials.username = username,
        .credentials.authentication.password = password,
        .session.keepalive = 120,
        .network.timeout_ms = 5000,
    };

    s_client = esp_mqtt_client_init(&mqtt_cfg);
    if (s_client == NULL) {
        ESP_LOGE(TAG, "Failed to init MQTT client");
        return ESP_FAIL;
    }

    esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    return ESP_OK;
}
esp_err_t mqtt_service_start(void)
{
    if (s_client == NULL) {
        return ESP_FAIL;
    }
    return esp_mqtt_client_start(s_client);
}

esp_err_t mqtt_service_disconnect(void)
{
    if (s_client == NULL) {
        return ESP_OK;
    }
    
    esp_mqtt_client_stop(s_client);
    esp_mqtt_client_destroy(s_client);
    s_client = NULL;
    s_connected = false;
    return ESP_OK;
}

esp_err_t mqtt_publish(const char *topic, const char *payload)
{
    if (!s_connected || s_client == NULL) {
        return ESP_FAIL;
    }

    // Gửi với QoS 1
    int msg_id = esp_mqtt_client_publish(s_client, topic, payload, 0, 1, 0);
    return (msg_id != -1) ? ESP_OK : ESP_FAIL;
}
esp_err_t mqtt_reconnect(void)
{
    if (s_client == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return esp_mqtt_client_reconnect(s_client);
}

esp_err_t mqtt_publish_pulse_data(uint32_t pulses, const char *timestamp)
{
    if (!s_connected || s_client == NULL) {
        return ESP_FAIL;
    }

    char payload[160];
    int len = snprintf(payload, sizeof(payload), "{\"pewpew\":%" PRIu32 ",\"ts\":\"%s\"}", pulses, timestamp);
    if (len < 0 || (size_t)len >= sizeof(payload)) {
        return ESP_FAIL;
    }

    return mqtt_publish("v1/devices/me/telemetry", payload);
}

bool mqtt_is_connected(void)
{
    return s_connected;
}