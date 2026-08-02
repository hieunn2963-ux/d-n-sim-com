#include <string.h>
#include <inttypes.h>
#include <time.h>
#include <stdlib.h>
#include <sys/time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "lwip/dns.h"
#include "lwip/ip_addr.h"
#include "simcon.h"
#include "mqtt_io.h"
#include "pluse.h"
#include "rtc_driver.h"
#include "sd_card.h"
#include "lp_iot.h"

static const char *TAG = "MAIN_APP";
static volatile uint8_t last_touch_state = 0;

static volatile bool s_modem_active = false;
static volatile bool s_mqtt_started = false;
static uint32_t s_network_lost_duration_sec = 0;
static volatile TickType_t s_next_modem_wake_tick = 0;
static volatile TickType_t s_last_pulse_tick = 0;
static SemaphoreHandle_t s_sd_mutex = NULL;

#define MQTT_HOST   "platform.grcvn.com"
#define MQTT_PORT   1883
#define MQTT_TOKEN  "vuFslmTYe1BPxzhfW0bh"
#define RAIN_PIN_NUM LP_IO_NUM_3
#define MAX_PENDING_RECORDS 20
#define PULSE_IDLE_TIMEOUT_MS 10000
#define ULP_LIGHT_SLEEP_SEC 30

typedef struct {
    char timestamp[32];
    uint32_t count;
} pending_record_t;

RTC_DATA_ATTR static pending_record_t s_pending_records[MAX_PENDING_RECORDS];
RTC_DATA_ATTR static int s_pending_count = 0;
static portMUX_TYPE s_pending_mux = portMUX_INITIALIZER_UNLOCKED;

static void on_sim_net_status(bool connected) {
    ESP_LOGI(TAG, "Trang thai mang SIM: %s", connected ? "Da ket noi" : "Chưa ket noi");
}

// Chỉ giữ logic format thời gian, KHÔNG gọi setenv/tzset ở đây
void format_rtc_timestamp(const struct tm *timeinfo, char *buf, size_t buf_len) 
{
    // Kiểm tra nếu năm < 2024 (tm_year tính từ 1900, 124 = năm 2024)
    if (timeinfo->tm_year < 124) {
        snprintf(buf, buf_len, "TIME_NOT_SYNCED");
        return;
    }
    strftime(buf, buf_len, "%Y-%m-%d %H:%M:%S", timeinfo);
}

void get_current_timestamp(char *buf, size_t buf_len) 
{
    struct tm timeinfo;
    if (rtc_get_time(&timeinfo) == ESP_OK) {
        format_rtc_timestamp(&timeinfo, buf, buf_len);
    } else {
        snprintf(buf, buf_len, "RTC_READ_ERROR");
    }
}

static void pending_queue_push(const char *timestamp, uint32_t count)
{
    bool buffer_full = false;
    portENTER_CRITICAL(&s_pending_mux);
    if (s_pending_count < MAX_PENDING_RECORDS) {
        strncpy(s_pending_records[s_pending_count].timestamp, timestamp, sizeof(s_pending_records[0].timestamp) - 1);
        s_pending_records[s_pending_count].timestamp[sizeof(s_pending_records[0].timestamp) - 1] = '\0';
        s_pending_records[s_pending_count].count = count;
        s_pending_count++;
    } else {
        buffer_full = true;
        memmove(&s_pending_records[0], &s_pending_records[1], sizeof(pending_record_t) * (MAX_PENDING_RECORDS - 1));
        strncpy(s_pending_records[MAX_PENDING_RECORDS - 1].timestamp, timestamp, sizeof(s_pending_records[0].timestamp) - 1);
        s_pending_records[MAX_PENDING_RECORDS - 1].timestamp[sizeof(s_pending_records[0].timestamp) - 1] = '\0';
        s_pending_records[MAX_PENDING_RECORDS - 1].count = count;
    }
    portEXIT_CRITICAL(&s_pending_mux);
    if (buffer_full) {
        ESP_LOGW(TAG, "Hang doi pending MQTT day (%d), bo ban ghi cu nhat", MAX_PENDING_RECORDS);
    }
}

static void pending_queue_flush(void)
{
    pending_record_t local_copy[MAX_PENDING_RECORDS];
    int count = 0;
    portENTER_CRITICAL(&s_pending_mux);
    count = s_pending_count;
    if (count > 0) memcpy(local_copy, s_pending_records, sizeof(pending_record_t) * count);
    s_pending_count = 0;
    portEXIT_CRITICAL(&s_pending_mux);

    if (count == 0) return;

    ESP_LOGI(TAG, "Dang gui bu %d ban ghi len MQTT...", count);
    for (int i = 0; i < count; i++) {
        if (!mqtt_is_connected()) {
            pending_queue_push(local_copy[i].timestamp, local_copy[i].count);
            continue;
        }
        char json_buffer[160];
        snprintf(json_buffer, sizeof(json_buffer), "{\"pewpew\":%" PRIu32 ",\"ts\":\"%s\"}",
                 local_copy[i].count, local_copy[i].timestamp);
        if (mqtt_publish("v1/devices/me/telemetry", json_buffer) == ESP_OK) {
            ESP_LOGI(TAG, "Da publish bu thanh cong: %s", json_buffer);
        } else {
            ESP_LOGE(TAG, "Publish bu that bai, dua lai vao hang doi: %s", json_buffer);
            pending_queue_push(local_copy[i].timestamp, local_copy[i].count);
        }
    }
}

void save_record_to_sd_and_queue(uint32_t pulses, const char *timestamp) 
{
    // 1. Bảo vệ việc ghi SD Card bằng Mutex
    if (s_sd_mutex != NULL && xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        esp_err_t err = sd_card_append_record(pulses, timestamp);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Ghi SD Card that bai: %s", esp_err_to_name(err));
        }
        xSemaphoreGive(s_sd_mutex);
    } else {
        ESP_LOGE(TAG, "Khong lay duoc SD Mutex!");
    }

    // 2. Kiểm tra kết nối MQTT ngay, nếu sống thì gửi luôn
    if (s_modem_active && mqtt_is_connected()) {
        mqtt_publish_pulse_data(pulses, timestamp);
        return;
    }

    // 3. Sửa lại kiểm tra dung lượng Queue dùng s_pending_count và MAX_PENDING_RECORDS
    if (s_pending_count >= MAX_PENDING_RECORDS) {
        ESP_LOGW(TAG, "Hang doi RAM da day! Bo qua luu Queue (du lieu da co tren SD)");
        return;
    }
    
    // Sửa lại đúng thứ tự tham số: (timestamp trước, pulses sau)
    pending_queue_push(timestamp, pulses);
}
void app_handle_mqtt_received_data(const char *topic, size_t topic_len, const char *data, size_t data_len) {
    printf("-> APP RECEIVE | Topic: %.*s | Data: %.*s\n", (int)topic_len, topic, (int)data_len, data);
}

static esp_err_t modem_init_and_connect_sim(void)
{
    simcom_power_on();
    if (simcom_start_ppp() != ESP_OK) {
        ESP_LOGE(TAG, "Khong the khoi dong modem SIM");
        return ESP_FAIL;
    }
    int wait_sec = 0;
    while (!simcom_get_network_status() && wait_sec < 60) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        wait_sec++;
    }
    if (!simcom_get_network_status()) {
        ESP_LOGE(TAG, "SIM khong dang ky duoc mang!");
        return ESP_FAIL;
    }
    s_modem_active = true;
    return ESP_OK;
}

static esp_err_t start_mqtt_client(void)
{
    if (mqtt_service_init(MQTT_HOST, MQTT_PORT, MQTT_TOKEN, NULL, app_handle_mqtt_received_data) != ESP_OK) {
        ESP_LOGE(TAG, "Khong the khoi tao MQTT");
        return ESP_FAIL;
    }
    if (mqtt_service_start() != ESP_OK) {
        ESP_LOGE(TAG, "Khong the bat MQTT client");
        return ESP_FAIL;
    }
    int mqtt_wait = 0;
    while (!mqtt_is_connected() && mqtt_wait < 20) {
        vTaskDelay(pdMS_TO_TICKS(500));
        mqtt_wait++;
    }
    if (!mqtt_is_connected()) {
        ESP_LOGE(TAG, "MQTT chua ket noi thanh cong!");
        return ESP_FAIL;
    }
    s_mqtt_started = true;
    return ESP_OK;
}

void restart_modem_and_mqtt_after_wake(void) 
{
    // 1. Trong Light Sleep, module SIM thường vẫn giữ kết nối mạng PPP
    // Chỉ kiểm tra, nếu rớt mạng mới thực hiện kết nối lại
    if (!modem_is_network_connected()) {
        ESP_LOGW(TAG, "Phat hien rot mang SIM sau Sleep -> Ket noi lai...");
        modem_reconnect_network();
    }

    // 2. Kiểm tra kết nối MQTT Client
    if (s_modem_active && !mqtt_is_connected()) {
        ESP_LOGI(TAG, "Ket noi lai MQTT Server...");
        mqtt_reconnect();
    }
}

static void enter_ulp_light_sleep(void)
{
    ESP_LOGI(TAG, "CPU vao light sleep, ULP giam sat IO3 trong %d giay...", ULP_LIGHT_SLEEP_SEC);

    // 1. Cấu hình nguồn đánh thức cho Light Sleep
    esp_sleep_enable_ulp_wakeup();
    esp_sleep_enable_timer_wakeup(ULP_LIGHT_SLEEP_SEC * 1000000ULL);

    // 2. Bắt đầu vào chế độ Light Sleep
    esp_err_t err = esp_light_sleep_start();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_light_sleep_start loi: %s", esp_err_to_name(err));
    }

    // ---- CPU VỪA TỈNH DẬY TỪ LIGHT SLEEP ----
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    if (cause == ESP_SLEEP_WAKEUP_ULP) {
        ESP_LOGI(TAG, "CPU thuc day do ULP phat hien xung tren IO3!");
    } else if (cause == ESP_SLEEP_WAKEUP_TIMER) {
        ESP_LOGI(TAG, "CPU thuc day do het thoi gian sleep (timer)!");
    } else {
        ESP_LOGI(TAG, "CPU thuc day, nguyen nhan: %d", cause);
    }

    // 3. Khôi phục kết nối SIM & MQTT sau khi tỉnh dậy
    restart_modem_and_mqtt_after_wake();

    // 4. Đọc TOÀN BỘ số xung ULP đếm được và reset bộ đếm trên ULP
    uint32_t ulp_pulses = ulp_take_edge_count();
    if (ulp_pulses > 0) {
        char timestamp[32];
        get_current_timestamp(timestamp, sizeof(timestamp));
        ESP_LOGI(TAG, "ULP da dem duoc %" PRIu32 " xung trong luc CPU ngu", ulp_pulses);
        
        // Lưu SD Card và đẩy vào hàng đợi MQTT
        save_record_to_sd_and_queue(ulp_pulses, timestamp);
    } else {
        ESP_LOGI(TAG, "Khong co xung nao trong luc CPU ngu");
    }

    // 5. Gửi lên MQTT các bản ghi còn pending
    pending_queue_flush();
}

void publish_snapshot_task(void *pvParameters)
{
    uint32_t previous_count = ulp_get_edge_count(); // Lưu số xung ở chu kỳ trước
    uint32_t silence_seconds = 0;             // Bộ đếm thời gian im lặng

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000)); // Mỗi giây thức dậy kiểm tra 1 lần

        // 1. Đọc số đếm hiện tại trực tiếp từ RAM của ULP
        uint32_t current_count = ulp_get_edge_count(); 

        // 2. Kiểm tra xem có xung mới phát sinh không
        if (current_count > previous_count) {
            // Có mưa! Reset lại đồng hồ đếm thời gian im lặng
            silence_seconds = 0;
            previous_count = current_count;
        } else {
            // Không có xung mới, cộng dồn thời gian im lặng
            silence_seconds++;
        }

        // 3. Nếu đã im lặng đủ 10 giây (tương đương 10 vòng lặp)
        if (silence_seconds >= (PULSE_IDLE_TIMEOUT_MS / 1000)) {
            
            // Nếu có xung được đếm thì mới lưu
            if (current_count > 0) {
                char timestamp[32];
                get_current_timestamp(timestamp, sizeof(timestamp));
                ESP_LOGI(TAG, "Im lang 10s, ghi SD %" PRIu32 " xung roi vao light sleep", current_count);
                
                save_record_to_sd_and_queue(current_count, timestamp);
                
                // LƯU Ý QUAN TRỌNG: Lưu xong phải reset bộ đếm của ULP về 0
                ulp_take_edge_count();
            }

            // 4. Cho CPU đi ngủ (ULP vẫn thức đếm tiếp)
            enter_ulp_light_sleep();

            // 5. Ngay khi CPU VỪA TỈNH DẬY: Reset các biến quản lý thời gian
            silence_seconds = 0;
            previous_count = ulp_get_edge_count(); // Cập nhật lại số đếm lỡ như ULP đếm được trong lúc ngủ
        }
    }
}
void supervisor_and_publish_task(void *pvParameters) {
    TickType_t last_wake_time = xTaskGetTickCount();
    const TickType_t checking_period = pdMS_TO_TICKS(1000);

    while (1) {
        vTaskDelayUntil(&last_wake_time, checking_period);

        if (!s_modem_active) {
            if (xTaskGetTickCount() < s_next_modem_wake_tick) continue;
            s_network_lost_duration_sec = 0;
            if (modem_init_and_connect_sim() == ESP_OK && start_mqtt_client() == ESP_OK) {
                pending_queue_flush();
            } else {
                s_next_modem_wake_tick = xTaskGetTickCount() + pdMS_TO_TICKS(10000);
            }
            continue;
        }

        if (!simcom_get_network_status()) {
            s_network_lost_duration_sec++;
            if (s_network_lost_duration_sec >= 30) {
                ESP_LOGE(TAG, "Network lost for too long! Resetting...");
                s_network_lost_duration_sec = 0;
                simcom_hardware_reset();
                s_modem_active = false;
                s_mqtt_started = false;
                s_next_modem_wake_tick = xTaskGetTickCount() + pdMS_TO_TICKS(10000);
                last_wake_time = xTaskGetTickCount();
            }
        } else {
            s_network_lost_duration_sec = 0;
        }
    }
}

void app_main(void) 
{
    // 1. Khởi tạo bộ nhớ NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // 2. Khởi tạo mạng & sự kiện hệ thống
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    simcom_register_net_callback(on_sim_net_status);

    // 3. Kết nối SIM & MQTT Server
    ESP_LOGI(TAG, "Dang ket noi SIM...");
    if (modem_init_and_connect_sim() == ESP_OK) {
        ESP_LOGI(TAG, "KET NOI SIM THANH CONG!");
    } else {
        ESP_LOGE(TAG, "THONG BAO: KET NOI SIM THAT BAI!");
    }

    ESP_LOGI(TAG, "Dang ket noi MQTT Server...");
    if (s_modem_active && start_mqtt_client() == ESP_OK) {
        ESP_LOGI(TAG, "KET NOI MQTT THANH CONG!");
    } else {
        ESP_LOGE(TAG, "THONG BAO: MQTT KET NOI THAT BAI!");
    }

    // 4. Khởi tạo SD Card & RTC
    ESP_LOGI(TAG, "Chay SD Card...");
    ret = init_sd_card();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Khoi dong the SD that bai! Ma loi: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "The SD da duoc start thanh cong");
    }

    if (rtc_init() == ESP_OK) {
        struct tm current_time = {0};
        if (rtc_get_time(&current_time) == ESP_OK) {
            char readable_time[32];
            format_rtc_timestamp(&current_time, readable_time, sizeof(readable_time));
            ESP_LOGI(TAG, "RTC read ok: %s", readable_time);
        } else {
            ESP_LOGW(TAG, "RTC read failed");
        }
    } else {
        ESP_LOGW(TAG, "RTC init failed");
    }

    // 5. Khởi chạy ULP LP-Core (Chỉ nạp và bật 1 LẦN DUY NHẤT khi cấp nguồn)
    ESP_LOGI(TAG, "Khoi tao ULP LP-Core dem xung ngam...");
    ulp_rain_cnt_init();
    init_ulp_program();

    // 7. Gửi bù các bản ghi còn tồn đọng trong RAM (nếu có kết nối)
    if (s_modem_active && mqtt_is_connected()) {
        pending_queue_flush();
    }
        // 6. Chỉ dùng ULP để đếm xung trên GPIO3
    ESP_LOGI(TAG, "Mode đếm xung....");
    xTaskCreate(publish_snapshot_task, "publish_snapshot", 4096, NULL, 5, NULL);
    xTaskCreate(supervisor_and_publish_task, "supervisor", 4096, NULL, 5, NULL);

    ESP_LOGI(TAG, "He thong khoi dong hoan tat!");
}