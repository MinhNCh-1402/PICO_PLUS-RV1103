#ifndef MODBUS_HANDLER_H
#define MODBUS_HANDLER_H

#include <stddef.h>
#include <stdint.h>

// Modbus RTU Frame Limits
#define MODBUS_MAX_ADU_LEN 256

// Shared stats
typedef struct {
  uint32_t rx_packets;
  uint32_t tx_packets;
  uint32_t crc_errors;
  char last_rx_hex[128];
  char last_tx_hex[128];
} modbus_stats_t;

extern modbus_stats_t rs232_modbus_stats;
extern modbus_stats_t rs485_modbus_stats;

/**
 * @brief Initialize Modbus stats
 */
void modbus_init_stats();

/**
 * @brief Calculate Modbus CRC16
 */
uint16_t modbus_crc16(uint8_t *data, uint16_t len);

/**
 * @brief Process an incoming Modbus RTU request and send a response
 * @param fd UART file descriptor
 * @param buf Incoming data buffer
 * @param len Length of received data
 * @param stats Pointer to stats structure to update
 */
void modbus_process_request(int fd, uint8_t *buf, int len,
                            modbus_stats_t *stats);

#endif // MODBUS_HANDLER_H
