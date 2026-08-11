#include "sd_card.h"
#include "driver/gpio.h"
#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"
#include <stdio.h>
#include <string.h>


// Định nghĩa các chân phần cứng SPI
#define SD_SCK_PIN 5  // IO5 (SCK)
#define SD_MOSI_PIN 6 // IO6 (MOSI)
#define SD_MISO_PIN 4 // IO4 (MISO)
#define SD_CS_PIN 7   // IO7 (CS)

// Chân điều khiển cấp nguồn 3.3V (Đã sửa theo đúng sơ đồ mạch)
#define POWER_SWITCH_PIN 19

static sdmmc_card_t *card;

esp_err_t init_sd_card(void) {
  gpio_config_t pwr_conf = {
      .intr_type = GPIO_INTR_DISABLE,
      .mode = GPIO_MODE_OUTPUT,
      .pin_bit_mask = (1ULL << POWER_SWITCH_PIN),
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .pull_up_en = GPIO_PULLUP_DISABLE,
  };
  gpio_config(&pwr_conf);

  // Bật nguồn cho thẻ nhớ
  gpio_set_level(POWER_SWITCH_PIN, 1);

  // Chờ 500ms để mạch cấp nguồn 3.3V_1 thực sự ổn định trước khi giao tiếp
  vTaskDelay(pdMS_TO_TICKS(500));

  spi_bus_config_t bus_cfg = {
      .mosi_io_num = SD_MOSI_PIN,
      .miso_io_num = SD_MISO_PIN,
      .sclk_io_num = SD_SCK_PIN,
      .quadwp_io_num = -1,
      .quadhd_io_num = -1,
      .max_transfer_sz = 4000,
  };

  esp_err_t ret = spi_bus_initialize(SPI2_HOST, &bus_cfg, SDSPI_DEFAULT_DMA);
  if (ret != ESP_OK) {
    return ret;
  }

  sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
  slot_config.gpio_cs = SD_CS_PIN;
  slot_config.gpio_cd = -1;
  slot_config.gpio_wp = -1;
  slot_config.host_id = SPI2_HOST;

  sdmmc_host_t host = SDSPI_HOST_DEFAULT();
  host.slot = SPI2_HOST;
  host.flags = SDMMC_HOST_FLAG_SPI;

  esp_vfs_fat_mount_config_t mount_config = {.format_if_mount_failed = false,
                                             .max_files = 5,
                                             .allocation_unit_size = 16 * 1024};

  ret = esp_vfs_fat_sdspi_mount(MOUNT_POINT, &host, &slot_config, &mount_config,
                                &card);
  if (ret != ESP_OK) {
    spi_bus_free(SPI2_HOST);
  }
  return ret;
}

esp_err_t read_data_from_sd(const char *filename, char *buffer,
                            size_t buffer_size) {
  char full_path[64];
  snprintf(full_path, sizeof(full_path), "%s/%s", MOUNT_POINT, filename);

  FILE *f = fopen(full_path, "r");
  if (f == NULL) {
    return ESP_FAIL;
  }

  if (fgets(buffer, buffer_size, f) == NULL) {
    fclose(f);
    return ESP_FAIL;
  }

  fclose(f);
  return ESP_OK;
}
esp_err_t append_data_to_sd(const char *filename, const char *data) {
  char full_path[64];
  snprintf(full_path, sizeof(full_path), "%s/%s", MOUNT_POINT, filename);

  FILE *f = fopen(full_path, "a");
  if (f == NULL) {
    return ESP_FAIL;
  }

  fputs(data, f);
  fclose(f);
  return ESP_OK;
}

esp_err_t remove_sd_file(const char *filename) {
  char full_path[64];
  snprintf(full_path, sizeof(full_path), "%s/%s", MOUNT_POINT, filename);
  if (remove(full_path) == 0) {
    return ESP_OK;
  }
  return ESP_FAIL;
}