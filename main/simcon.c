#include "simcon.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_modem_api.h"
#include "esp_netif.h"
#include "esp_netif_ppp.h"
#include "freertos/task.h"

static const char *TAG = "SIMCOM_DRIVER";

static esp_modem_dce_t *s_dce = NULL;
static esp_netif_t *s_ppp_netif = NULL;
static simcom_net_status_cb_t net_status_cb = NULL;
static volatile bool g_has_ppp_ip = false;

static void on_ppp_changed(void *arg, esp_event_base_t event_base,
                           int32_t event_id, void *event_data) {
  if (event_id == NETIF_PPP_ERRORUSER) {
    g_has_ppp_ip = false;
    if (net_status_cb != NULL) {
      net_status_cb(false);
    }
  }
}

/* ---- Sự kiện IP: đây là nơi xác nhận thật sự đã có Internet qua SIM ---- */
static void on_ip_event(void *arg, esp_event_base_t event_base,
                        int32_t event_id, void *event_data) {
  if (event_id == IP_EVENT_PPP_GOT_IP) {
    ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
    ESP_LOGI(TAG, "PPP got IP: " IPSTR, IP2STR(&event->ip_info.ip));

    // Đặt PPP netif làm Default Netif cho toàn bộ hệ thống để định tuyến tất cả các kết nối TCP socket
    esp_netif_set_default_netif(s_ppp_netif);

    // Thêm DNS Google (8.8.8.8) để hỗ trợ phân giải tên miền host MQTT
    esp_netif_dns_info_t dns_info;
    esp_netif_str_to_ip4("8.8.8.8", &dns_info.ip.u_addr.ip4);
    dns_info.ip.type = ESP_IPADDR_TYPE_V4;
    esp_netif_set_dns_info(s_ppp_netif, ESP_NETIF_DNS_MAIN, &dns_info);

    g_has_ppp_ip = true;
    if (net_status_cb != NULL) {
      net_status_cb(true);
    }
  } else if (event_id == IP_EVENT_PPP_LOST_IP) {
    ESP_LOGW(TAG, "PPP lost IP");
    g_has_ppp_ip = false;
    if (net_status_cb != NULL) {
      net_status_cb(false);
    }
  }
}

void simcom_power_on(void) {
  ESP_LOGI(TAG, "Starting SIMCom power on sequence...");

  gpio_config_t io_conf = {.pin_bit_mask = (1ULL << SIMCOM_PWRKEY_PIN),
                           .mode = GPIO_MODE_OUTPUT,
                           .pull_up_en = GPIO_PULLUP_DISABLE,
                           .pull_down_en = GPIO_PULLDOWN_DISABLE,
                           .intr_type = GPIO_INTR_DISABLE};
  gpio_config(&io_conf);

  // Khởi động PWRKEY active-low
  gpio_set_level(SIMCOM_PWRKEY_PIN, 1);
  vTaskDelay(pdMS_TO_TICKS(100));

  gpio_set_level(SIMCOM_PWRKEY_PIN, 0);
  vTaskDelay(pdMS_TO_TICKS(1500));

  gpio_set_level(SIMCOM_PWRKEY_PIN, 1);
  vTaskDelay(pdMS_TO_TICKS(2000));
}

static esp_err_t simcom_enter_data_mode(void) {
  const int max_retries = 3;
  for (int attempt = 1; attempt <= max_retries; attempt++) {
    esp_err_t cmd_err = esp_modem_set_mode(s_dce, ESP_MODEM_MODE_COMMAND);
    if (cmd_err != ESP_OK) {
      ESP_LOGW(TAG, "esp_modem_set_mode(COMMAND) failed: %s",
               esp_err_to_name(cmd_err));
    }
    vTaskDelay(pdMS_TO_TICKS(1000));

    esp_err_t data_err = esp_modem_set_mode(s_dce, ESP_MODEM_MODE_DATA);
    if (data_err == ESP_OK) {
      ESP_LOGI(TAG, "DATA mode entered successfully");
      return ESP_OK;
    }

    ESP_LOGW(TAG, "esp_modem_set_mode(DATA) failed: %s",
             esp_err_to_name(data_err));
    if (attempt < max_retries) {
      ESP_LOGI(TAG, "Retry after command-mode reset");
      vTaskDelay(pdMS_TO_TICKS(1000));
    }
  }
  return ESP_FAIL;
}

static void simcom_cleanup_uart_init(void) {
  if (s_dce != NULL) {
    esp_modem_destroy(s_dce);
    s_dce = NULL;
  }
  if (s_ppp_netif != NULL) {
    esp_netif_destroy(s_ppp_netif);
    s_ppp_netif = NULL;
  }
}

esp_err_t simcom_start_ppp(void) {
  if (s_dce != NULL || s_ppp_netif != NULL) {
    simcom_cleanup_uart_init();
  }

  esp_netif_config_t netif_ppp_config = ESP_NETIF_DEFAULT_PPP();
  s_ppp_netif = esp_netif_new(&netif_ppp_config);
  if (s_ppp_netif == NULL) {
    ESP_LOGE(TAG, "Failed to create PPP netif");
    return ESP_FAIL;
  }

  esp_modem_dce_config_t dce_config = ESP_MODEM_DCE_DEFAULT_CONFIG(SIMCOM_APN);

  esp_modem_dte_config_t dte_config = ESP_MODEM_DTE_DEFAULT_CONFIG();
  dte_config.uart_config.tx_io_num = SIMCOM_UART_TX_PIN;
  dte_config.uart_config.rx_io_num = SIMCOM_UART_RX_PIN;
  dte_config.uart_config.baud_rate = SIMCOM_UART_BAUD;
  dte_config.uart_config.port_num = SIMCOM_UART_PORT;
  dte_config.uart_config.rx_buffer_size = SIMCOM_RX_BUF_SIZE;

  s_dce = esp_modem_new_dev(ESP_MODEM_DCE_SIM7600, &dte_config, &dce_config,
                            s_ppp_netif);
  if (s_dce == NULL) {
    ESP_LOGE(TAG, "Failed to create SIM7600 DCE");
    simcom_cleanup_uart_init();
    return ESP_FAIL;
  }

  static bool handlers_registered = false;
  if (!handlers_registered) {
    ESP_ERROR_CHECK(esp_event_handler_register(
        NETIF_PPP_STATUS, ESP_EVENT_ANY_ID, &on_ppp_changed, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_PPP_GOT_IP,
                                               &on_ip_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_PPP_LOST_IP,
                                               &on_ip_event, NULL));
    handlers_registered = true;
  }

  // Optional: Set APN explicitly if module cần
  if (esp_modem_set_apn(s_dce, SIMCOM_APN) != ESP_OK) {
    ESP_LOGE(TAG, "Failed to set APN");
    simcom_cleanup_uart_init();
    return ESP_FAIL;
  }
  return simcom_enter_data_mode();
}

bool simcom_is_ppp_up(void) { return g_has_ppp_ip; }

void simcom_hardware_reset(void) {
  ESP_LOGW(TAG, "!!! HARDWARE RESET TRIGGERED !!!");

  g_has_ppp_ip = false;
  simcom_cleanup_uart_init();

  gpio_set_level(SIMCOM_PWRKEY_PIN, 0);
  vTaskDelay(pdMS_TO_TICKS(100));
  gpio_set_level(SIMCOM_PWRKEY_PIN, 1);
  vTaskDelay(pdMS_TO_TICKS(1000));

  simcom_power_on();

  if (simcom_start_ppp() != ESP_OK) {
    ESP_LOGE(TAG, "simcom_uart_init() failed after hardware reset");
  }
}

void simcom_register_net_callback(simcom_net_status_cb_t cb) {
  net_status_cb = cb;
}
static bool simcom_check_at_ready(void) {
  if (s_dce == NULL) {
    return false;
  }
  return esp_modem_command(s_dce, "AT", NULL, 1000) == ESP_OK;
}

esp_err_t simcom_power_on_if_needed(void) {
  if (s_dce != NULL && simcom_check_at_ready()) {
    ESP_LOGI(TAG, "Modem already active");
    return ESP_OK;
  }
  simcom_power_on();
  return ESP_OK;
}
bool simcom_get_network_status(void) { return simcom_is_ppp_up(); }

bool modem_is_network_connected(void) { return simcom_get_network_status(); }

esp_err_t modem_reconnect_network(void) {
  if (simcom_get_network_status()) {
    return ESP_OK;
  }

  return simcom_start_ppp();
}
