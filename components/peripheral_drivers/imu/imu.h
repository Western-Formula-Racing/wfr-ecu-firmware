#pragma once

#define ACCEL_RANGE 
#include <stdint.h>

// range setting 0 (+-3g): full scale = 1.5g * 2^(range+1) = 3000 mG
#define ACCEL_TO_mG(x) (((float)(x) / 32768.0f) * 3000.0f)
// range setting 0x04 (+-125 deg/s): 262.144 LSB per deg/s
#define GYRO_TO_DPS(x) ((float)(x) / 262.144f)

typedef enum {
  ACC_CHIP_ID = 0x00,
  ACC_ERR_REG = 0x02,
  ACC_STATUS = 0x03,
  ACC_X_LSB = 0x12,
  ACC_X_MSB = 0x13,
  ACC_Y_LSB = 0x14,
  ACC_Y_MSB = 0x15,
  ACC_Z_LSB = 0x16,
  ACC_Z_MSB = 0x17,
  SENSORTIME_0 = 0x18,
  SENSORTIME_1 = 0x19,
  SENSORTIME_2 = 0x1A,
  ACC_INT_STAT_1 = 0x1D,
  TEMP_MSB = 0x22,
  TEMP_LSB = 0x23,
  FIFO_LENGTH_0 = 0x24,
  FIFO_LENGTH_1 = 0x25,
  FIFO_DATA = 0x26,
  ACC_CONF = 0x40,
  ACC_RANGE = 0x41,
  FIFO_DOWNS = 0x45,
  FIFO_WTM_0 = 0x46,
  FIFO_WTM_1 = 0x47,
  FIFO_CONFIG_0 = 0x48,
  FIFO_CONFIG_1 = 0x49,
  INT1_IO_CTRL = 0x53,
  INT2_IO_CTRL = 0x54,
  INT_MAP_DATA = 0x58,
  ACC_SELF_TEST = 0x6D,
  ACC_PWR_CONF = 0x7C,
  ACC_PWR_CTRL = 0x7D,
  ACC_SOFTRESET = 0x7E,
} accel_reg_e;

typedef enum {
  GYRO_CHIP_ID = 0x00,
  RATE_X_LSB = 0x02,
  RATE_X_MSB = 0x03,
  RATE_Y_LSB = 0x04,
  RATE_Y_MSB = 0x05,
  RATE_Z_LSB = 0x06,
  RATE_Z_MSB = 0x07,
  GYRO_INT_STAT_1 = 0x0A,
  GYRO_FIFO_STATUS = 0x0E,
  GYRO_RANGE = 0x0F,
  GYRO_BANDWIDTH = 0x10,
  GYRO_LPM1 = 0x11,
  GYRO_SOFTRESET = 0x14,
  GYRO_INT_CTRL = 0x15,
  INT3_INT4_IO_CONF = 0x16,
  INT3_INT4_IO_MAP = 0x18,
  GYRO_FIFO_WM_EN = 0x1E,
  GYRO_FIFO_EXT_INT_S = 0x34,
  GYRO_SELF_TEST = 0x3C,
  GYRO_FIFO_CONFIG_0 = 0x3D,
  GYRO_FIFO_CONFIG_1 = 0x3E,
  GYRO_FIFO_DATA = 0x3F,
} gyro_reg_e;

void imu_init();
uint8_t gyro_read_reg(gyro_reg_e reg);
uint8_t accel_read_reg(accel_reg_e reg);
void readAccel(float* x, float* y, float* z);
void readGyro(float* x, float* y, float* z);
uint8_t accel_read_reg(accel_reg_e reg);