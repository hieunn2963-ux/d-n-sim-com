#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lp_iot.h"
#include "mqtt_io.h"
#include "nvs_flash.h"
#include "rtc_driver.h"
#include "sd_card.h"
#include "simcon.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static const char *TAG = "MAIN_APP";

// Biến đếm tổng số xung tích lũy - lưu trong RTC_DATA_ATTR (giữ qua các lần
// sleep)
RTC_DATA_ATTR static uint32_t g_total_pulses = 0;

#define MQTT_HOST "platform.grcvn.com"
#define MQTT_PORT 1883
#define MQTT_TOKEN "vuFslmTYe1BPxzhfW0bh"

// Thời gian warm-up ban đầu trước khi vào chu kỳ sleep lần đầu (ms)
#define WARMUP_DELAY_MS 10000UL
// Chu kỳ light sleep (giây)
#define SLEEP_DURATION_S 60ULL

static const char *TAG_MODEM = "MODEM_CTL";

static void get_timestamp(char *buf, size_t len) {
  struct tm t = {0};
  if (rtc_get_time(&t) == ESP_OK && t.tm_year >= 124) {
    snprintf(buf, len, "%04d-%02d-%02dT%02d:%02d:%02dZ", t.tm_year + 1900,
             t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
  } else {
    snprintf(buf, len, "TIME_NOT_SYNCED");
  }
}

static void send_pending_records_from_sd(void) {
  char full_path[64];
  snprintf(full_path, sizeof(full_path), "%s/pending_queue.txt", MOUNT_POINT);

  FILE *f = fopen(full_path, "r");
  if (f == NULL) {
    return; // Khong co du lieu offline can gui bu
  }

  ESP_LOGI(TAG_MODEM, "Phat hien du lieu offline trong pending_queue.txt, bat dau GUI BU...");

  char line[256];
  int success_count = 0;
  while (fgets(line, sizeof(line), f) != NULL) {
    line[strcspn(line, "\r\n")] = 0;
    if (strlen(line) == 0) continue;

    if (mqtt_publish("v1/devices/me/telemetry", line) == ESP_OK) {
      ESP_LOGI(TAG_MODEM, "Da GUI BU thanh cong SD Record: %s", line);
      success_count++;
      vTaskDelay(pdMS_TO_TICKS(300));
    } else {
      ESP_LOGE(TAG_MODEM, "Gui bu that bai tai record: %s, dung quy trinh", line);
      break;
    }
  }
  fclose(f);

  if (success_count > 0) {
    remove_sd_file("pending_queue.txt");
    ESP_LOGI(TAG_MODEM, "Da GUI BU thanh cong %d ban tin! Da xoa pending_queue.txt", success_count);
  }
}

static void send_pulses_then_shutdown_modem(uint32_t pulses,
                                            const char *timestamp) {
  ESP_LOGI(TAG_MODEM, "Bat modem gui du lieu & gui bu du lieu offline...");

  // 1. Bật nguồn và khởi động PPP
  simcom_power_on();
  if (simcom_start_ppp() != ESP_OK) {
    ESP_LOGE(TAG_MODEM, "Khong the bat PPP Modem, du lieu offline se duoc giu tren SD de gui bu sau");
    return;
  }

  // 2. Chờ có IP (tối đa 60s)
  int wait_s = 0;
  while (!simcom_get_network_status() && wait_s < 60) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    wait_s++;
  }
  if (!simcom_get_network_status()) {
    ESP_LOGE(TAG_MODEM, "Khong co mang sau %ds, giu du lieu tren SD de gui bu sau", wait_s);
    return;
  }
  ESP_LOGI(TAG_MODEM, "Modem co IP sau %ds", wait_s);

  // 3. Khởi động MQTT
  if (mqtt_service_init(MQTT_HOST, MQTT_PORT, MQTT_TOKEN, NULL, NULL) !=
      ESP_OK) {
    ESP_LOGE(TAG_MODEM, "mqtt_service_init that bai");
    return;
  }
  if (mqtt_service_start() != ESP_OK) {
    ESP_LOGE(TAG_MODEM, "mqtt_service_start that bai");
    return;
  }

  // 4. Chờ MQTT connect (tối đa 10s)
  int mqtt_wait = 0;
  while (!mqtt_is_connected() && mqtt_wait < 20) {
    vTaskDelay(pdMS_TO_TICKS(500));
    mqtt_wait++;
  }
  if (!mqtt_is_connected()) {
    ESP_LOGE(TAG_MODEM, "MQTT chua ket noi sau %ds, giu du lieu tren SD de gui bu sau", mqtt_wait / 2);
    mqtt_service_disconnect();
    return;
  }

  // 5. Gửi toàn bộ dữ liệu (bản tin mới + dữ liệu offline gửi bù trên SD Card)
  send_pending_records_from_sd();

  // 6. Dừng MQTT và tắt Modem để tiết kiệm điện
  vTaskDelay(pdMS_TO_TICKS(500)); // chờ broker nhận
  mqtt_service_disconnect();
  ESP_LOGI(TAG_MODEM, "MQTT disconnected. Tat Modem de tiet kiem dien.");
}

void fixed_sleep_and_collect_task(void *pvParameters) {
  ESP_LOGI(TAG, "=== Task chu ky 1 phut khoi dong ===");
  ESP_LOGI(TAG, "Khoi chay kiem tra SIMCom Modem lan dau...");
  send_pulses_then_shutdown_modem(0, "STARTUP_CHECK");

  while (1) {
    // --- Cấu hình timer wakeup & tắt ULP wakeup threshold ---
    ulp_set_wakeup_threshold(0); // ULP đếm ngầm, không đánh thức CPU
    esp_sleep_enable_timer_wakeup(SLEEP_DURATION_S * 1000000ULL);

    ESP_LOGI(TAG, "CPU vao Light Sleep %llus (ULP dang dem xung ngam)...",
             SLEEP_DURATION_S);
    vTaskDelay(pdMS_TO_TICKS(100)); // flush UART log

    esp_err_t err = esp_light_sleep_start();
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "esp_light_sleep_start loi: %s", esp_err_to_name(err));
    }

    uint32_t pulses = ulp_take_edge_count();

    char timestamp[64];
    get_timestamp(timestamp, sizeof(timestamp));

    ESP_LOGI(TAG,
             ">>> CPU THUC DAY! Xung trong %llus: %" PRIu32 " | Thoi gian: %s",
             SLEEP_DURATION_S, pulses, timestamp);

    if (pulses > 0) {
      g_total_pulses += pulses;

      // 1. Ghi vào SD Card file log lịch sử lâu dài
      char record[160];
      snprintf(record, sizeof(record), "%s,%" PRIu32 ",Tong:%" PRIu32 "\n",
               timestamp, pulses, g_total_pulses);
      if (append_data_to_sd("pulse_log.txt", record) == ESP_OK) {
        ESP_LOGI(TAG, "SD Card Log OK: %s", record);
      } else {
        ESP_LOGE(TAG, "Ghi SD Card pulse_log.txt that bai!");
      }

      // 2. Ghi payload JSON vào hàng đợi offline pending_queue.txt trên SD Card
      char json_payload[160];
      snprintf(json_payload, sizeof(json_payload),
               "{\"pewpew\":%" PRIu32 ",\"total\":%" PRIu32 ",\"ts\":\"%s\"}\n",
               pulses, g_total_pulses, timestamp);
      append_data_to_sd("pending_queue.txt", json_payload);

      // 3. Bật Modem → Gửi toàn bộ dữ liệu (bản tin mới & gửi bù các bản tin offline) → Tắt Modem
      send_pulses_then_shutdown_modem(pulses, timestamp);

    } else {
      ESP_LOGI(TAG, "Khong co xung mua nao trong %llus qua.", SLEEP_DURATION_S);
    }
  }
}

// ======================================================
// app_main: Khởi động hệ thống
// ======================================================
void app_main(void) {
  // 1. NVS Flash
  esp_err_t ret = nvs_flash_init();
  if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
      ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    ret = nvs_flash_init();
  }
  ESP_ERROR_CHECK(ret);
  ESP_LOGI(TAG, "NVS Flash OK");

  // 2. SD Card
  ret = init_sd_card();
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "SD Card that bai: %s", esp_err_to_name(ret));
  } else {
    ESP_LOGI(TAG, "SD Card OK");
  }

  // 3. RTC
  if (rtc_init() == ESP_OK) {
    char timestamp[64];
    get_timestamp(timestamp, sizeof(timestamp));
    ESP_LOGI(TAG, "RTC OK - Thoi gian: %s", timestamp);
  } else {
    ESP_LOGW(TAG, "RTC init that bai");
  }

  // 4. Khởi tạo GPIO + ULP (đếm xung ngầm 24/7)
  jst_hardware_init();
  init_ulp_program();
  ulp_set_wakeup_threshold(0); // ULP đếm ngầm, không ngắt CPU
  ESP_LOGI(TAG, "ULP LP-Core running: dem xung ngam 24/7");

  // 5. Khởi tạo Network stack (PHẢI trước khi dùng Modem/MQTT)
  //    Làm điều này trước khi tạo task Sleep để tránh Race Condition
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  simcom_register_net_callback(NULL); // callback tuỳ chọn, không cần ở đây

  ESP_LOGI(TAG, "Network stack da khoi tao. Bat dau task chu ky...");

  // 6. Tạo task quản lý Sleep CÓ WARM-UP 10s (sau khi network stack đã sẵn
  // sàng)
  //    Task sẽ tự bật/tắt Modem mỗi khi có xung để tiết kiệm điện
  xTaskCreate(fixed_sleep_and_collect_task, "sleep_collect", 8192, NULL, 5,
              NULL);
}