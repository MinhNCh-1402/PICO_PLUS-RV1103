#ifndef MPU6050_H
#define MPU6050_H

#include <pthread.h>
#include <stdint.h>

extern pthread_mutex_t mpu_mutex;

#define MPU6050_ADDR 0x68
#define MPU6050_PWR_MGMT_1 0x6B
#define MPU6050_ACCEL_XOUT_H 0x3B

typedef struct {
  int16_t accel_x_raw;
  int16_t accel_y_raw;
  int16_t accel_z_raw;
  int16_t gyro_x_raw;
  int16_t gyro_y_raw;
  int16_t gyro_z_raw;
  int16_t temp_raw;

  float accel_x;
  float accel_y;
  float accel_z;
  float temp_c;

  // Calculated Angles
  float roll;
  float pitch;
  char last_raw[128];
} mpu6050_data_t;

/**
 * @brief Initialize MPU6050
 * @param i2c_bus Path to I2C device (e.g., "/dev/i2c-3")
 * @return 0 on success, -1 on failure
 */
int mpu6050_init(const char *i2c_bus);

/**
 * @brief Read data from MPU6050
 * @param data Pointer to store read data
 * @return 0 on success, -1 on failure
 */
int mpu6050_read(mpu6050_data_t *data);

#endif // MPU6050_H
