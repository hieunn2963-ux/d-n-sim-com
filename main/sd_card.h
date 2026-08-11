#ifndef SD_CARD_H
#define SD_CARD_H

#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>

#define MOUNT_POINT "/sdcard"

esp_err_t init_sd_card(void);
esp_err_t read_data_from_sd(const char *filename, char *buffer,
                            size_t buffer_size);
esp_err_t append_data_to_sd(const char *filename, const char *data);
esp_err_t remove_sd_file(const char *filename);
#endif