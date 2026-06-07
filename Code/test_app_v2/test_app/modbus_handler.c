#include "include/modbus_handler.h"
#include "include/gps_module.h"
#include "include/mpu6050.h"
#include "include/uart_handler.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void to_hex(const uint8_t *in, size_t len, char *out, size_t out_len) {
  size_t i;
  for (i = 0; i < len && (i * 3 + 2) < out_len; i++) {
    sprintf(out + i * 3, "%02X ", in[i]);
  }
  if (len > 0)
    out[i * 3 - 1] = '\0';
  else
    out[0] = '\0';
}

// Stats definitions
modbus_stats_t rs232_modbus_stats = {0, 0, 0};
modbus_stats_t rs485_modbus_stats = {0, 0, 0};

extern pthread_mutex_t mpu_mutex;
extern pthread_mutex_t gps_mutex;
extern mpu6050_data_t current_mpu_data;
extern gps_data_t current_gps_data;

void modbus_init_stats() {
  memset(&rs232_modbus_stats, 0, sizeof(modbus_stats_t));
  memset(&rs485_modbus_stats, 0, sizeof(modbus_stats_t));
}

uint16_t modbus_crc16(uint8_t *data, uint16_t len) {
  uint16_t crc = 0xFFFF;
  for (int pos = 0; pos < len; pos++) {
    crc ^= (uint16_t)data[pos];
    for (int i = 8; i != 0; i--) {
      if ((crc & 0x0001) != 0) {
        crc >>= 1;
        crc ^= 0xA001;
      } else {
        crc >>= 1;
      }
    }
  }
  return crc;
}

void modbus_process_request(int fd, uint8_t *buf, int len,
                            modbus_stats_t *stats) {
  if (len < 4)
    return; // Min frame: SlaveAddr(1) + Func(1) + CRC(2)

  uint16_t received_crc = (buf[len - 1] << 8) | buf[len - 2];
  uint16_t calculated_crc = modbus_crc16(buf, len - 2);

  if (received_crc != calculated_crc) {
    stats->crc_errors++;
    return;
  }

  to_hex(buf, len, stats->last_rx_hex, sizeof(stats->last_rx_hex));
  stats->rx_packets++;

  uint8_t slave_addr = buf[0];
  uint8_t func_code = buf[1];

  // We only support Slave ID 1 for now
  if (slave_addr != 1)
    return;

  if (func_code == 0x03) { // Read Holding Registers
    uint16_t start_reg = (buf[2] << 8) | buf[3];
    uint16_t reg_count = (buf[4] << 8) | buf[5];

    uint8_t response[MODBUS_MAX_ADU_LEN];
    response[0] = slave_addr;
    response[1] = func_code;
    response[2] = reg_count * 2; // Byte count

    int offset = 3;
    for (int i = 0; i < reg_count; i++) {
      uint16_t val = 0;
      int reg = start_reg + i;

      if (reg == 0) { // Roll * 100
        pthread_mutex_lock(&mpu_mutex);
        val = (int16_t)(current_mpu_data.roll * 100);
        pthread_mutex_unlock(&mpu_mutex);
      } else if (reg == 1) { // Pitch * 100
        pthread_mutex_lock(&mpu_mutex);
        val = (int16_t)(current_mpu_data.pitch * 100);
        pthread_mutex_unlock(&mpu_mutex);
      } else if (reg == 2) { // Temp * 100
        pthread_mutex_lock(&mpu_mutex);
        val = (int16_t)(current_mpu_data.temp_c * 100);
        pthread_mutex_unlock(&mpu_mutex);
      } else if (reg == 10) { // GPS Fix
        pthread_mutex_lock(&gps_mutex);
        val = current_gps_data.valid;
        pthread_mutex_unlock(&gps_mutex);
      }

      response[offset++] = (val >> 8) & 0xFF;
      response[offset++] = val & 0xFF;
    }

    uint16_t crc = modbus_crc16(response, offset);
    response[offset++] = crc & 0xFF;
    response[offset++] = (crc >> 8) & 0xFF;

    to_hex(response, offset, stats->last_tx_hex, sizeof(stats->last_tx_hex));
    uart_send(fd, (char *)response, offset);
    stats->tx_packets++;
  }
}
