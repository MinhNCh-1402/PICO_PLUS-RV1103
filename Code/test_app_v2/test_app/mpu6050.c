#define _GNU_SOURCE
#include "include/mpu6050.h"
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int mpu_fd = -1;

int mpu6050_init(const char *i2c_bus) {
  if ((mpu_fd = open(i2c_bus, O_RDWR)) < 0) {
    perror("MPU6050: Failed to open I2C bus");
    return -1;
  }

  if (ioctl(mpu_fd, I2C_SLAVE, MPU6050_ADDR) < 0) {
    perror("MPU6050: Failed to acquire bus access and/or talk to slave");
    return -1;
  }

  // Wake up MPU6050 (Write 0 to PWR_MGMT_1)
  char buf[2];
  buf[0] = MPU6050_PWR_MGMT_1;
  buf[1] = 0x00;
  if (write(mpu_fd, buf, 2) != 2) {
    perror("MPU6050: Failed to wake up sensor");
    return -1;
  }

  return 0;
}

int mpu6050_read(mpu6050_data_t *data) {
  if (mpu_fd < 0)
    return -1;

  // Start reading from ACCEL_XOUT_H (0x3B) -> 14 bytes total
  char reg = MPU6050_ACCEL_XOUT_H;
  if (write(mpu_fd, &reg, 1) != 1)
    return -1;

  uint8_t buf[14];
  if (read(mpu_fd, buf, 14) != 14)
    return -1;

  // Store raw hex
  for (int i = 0; i < 14; i++) {
    sprintf(data->last_raw + i * 3, "%02X ", buf[i]);
  }
  data->last_raw[14 * 3 - 1] = '\0';

  // Parse Raw Data (High byte first)
  data->accel_x_raw = (buf[0] << 8) | buf[1];
  data->accel_y_raw = (buf[2] << 8) | buf[3];
  data->accel_z_raw = (buf[4] << 8) | buf[5];
  data->temp_raw = (buf[6] << 8) | buf[7];
  data->gyro_x_raw = (buf[8] << 8) | buf[9];
  data->gyro_y_raw = (buf[10] << 8) | buf[11];
  data->gyro_z_raw = (buf[12] << 8) | buf[13];

  // Convert to meaningful units
  // Accel LSB/g = 16384 (default 2g range)
  data->accel_x = data->accel_x_raw / 16384.0f;
  data->accel_y = data->accel_y_raw / 16384.0f;
  data->accel_z = data->accel_z_raw / 16384.0f;

  // Temp formula: (Raw / 340.0) + 36.53
  data->temp_c = (data->temp_raw / 340.0f) + 36.53f;

  // Calculate Angles (Pitch & Roll) using Accelerometer
  // Roll = atan2(Y, Z)
  // Pitch = atan2(-X, sqrt(Y*Y + Z*Z))
  // Convert to degrees (180/PI)
  data->roll = atan2(data->accel_y, data->accel_z) * 180.0 / M_PI;
  data->pitch = atan2(-data->accel_x, sqrt(data->accel_y * data->accel_y +
                                           data->accel_z * data->accel_z)) *
                180.0 / M_PI;

  return 0;
}
