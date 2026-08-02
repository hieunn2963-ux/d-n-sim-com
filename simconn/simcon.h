#ifndef SIMCON_H
#define SIMCON_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/uart.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SIMCOM_PWRKEY_PIN    20   /**< GPIO kết nối tới chân PWRKEY của SIMCom */
#define SIMCOM_UART_TX_PIN   11   /**< GPIO ESP32 xuất tín hiệu sang RXD của SIM */
#define SIMCOM_UART_RX_PIN   10   /**< GPIO ESP32 nhận tín hiệu từ TXD của SIM */

/* Cấu hình UART */
#define SIMCOM_UART_PORT     UART_NUM_1
#define SIMCOM_UART_BAUD     115200
#define SIMCOM_RX_BUF_SIZE   2048


#define SIMCOM_APN            "v-internet"

typedef void (*simcom_net_status_cb_t)(bool registered);
void simcom_power_on(void);
bool simcom_get_network_status(void);
void simcom_hardware_reset(void);
void simcom_register_net_callback(simcom_net_status_cb_t cb);
esp_err_t simcom_power_on_if_needed(void);
esp_err_t simcom_start_ppp(void);
bool simcom_is_ppp_up(void);

bool modem_is_network_connected(void);
esp_err_t modem_reconnect_network(void);

#ifdef __cplusplus
}
#endif

#endif 
