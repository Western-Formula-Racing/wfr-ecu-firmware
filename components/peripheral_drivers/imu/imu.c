#include "driver/spi_master.h"
#include "esp_log.h"
#include "peripheral_drivers.h"
#include "esp_err.h"
#include "imu.h"
#include "config.h"


spi_device_handle_t accelHandle;
spi_device_handle_t gyroHandle;

void imu_init(){
  spi_device_interface_config_t accel_cfg = {
    .mode = 0,
    .clock_speed_hz = 10*1000*1000, // 10MHz
    .spics_io_num = PIN_ACCEL_CS,
    .queue_size = 1,
  };
  ESP_ERROR_CHECK(spi_bus_add_device(ECU_SPI_HOST, &accel_cfg, &accelHandle));

  spi_device_interface_config_t gyro_cfg = accel_cfg;
  gyro_cfg.spics_io_num = PIN_GYRO_CS;
  ESP_ERROR_CHECK(spi_bus_add_device(ECU_SPI_HOST, &gyro_cfg, &gyroHandle));

  //dummy accel read to enable spi mode
  accel_read_reg(ACC_CHIP_ID);
  // configure range and filters
  spi_transaction_t t = {
    .flags = SPI_TRANS_USE_TXDATA,
    .length = 16,
    .tx_data = {ACC_CONF, (0x08<<4) | 0x06 } // 4-fold oversampling, output data rate of 25Hz
  };
  spi_device_polling_transmit(accelHandle, &t);
  uint8_t reg_default = accel_read_reg(ACC_RANGE);
  t.tx_data[0] = ACC_RANGE;
  t.tx_data[1] = (reg_default & 0xFC); // set range to +-3g
  spi_device_polling_transmit(accelHandle, &t);
  //turn accelerometer on
  t.tx_data[0] = ACC_PWR_CTRL;
  t.tx_data[1] = 0x04;
  spi_device_polling_transmit(accelHandle, &t);
  t.tx_data[0] = ACC_PWR_CONF;
  t.tx_data[1] = 0x00;
  spi_device_polling_transmit(accelHandle, &t);
  //gyro range config:
  t.tx_data[0] = GYRO_RANGE;
  t.tx_data[1] = 0x04;  //+- 125 degrees per second of range
  spi_device_polling_transmit(gyroHandle, &t);
  //gyro bandwidth config:
  t.tx_data[0] = GYRO_BANDWIDTH;
  t.tx_data[1] = 0x03;  //400Hz ODR, 47Hz filter bandwith
  spi_device_polling_transmit(gyroHandle, &t);
}

uint8_t gyro_read_reg(gyro_reg_e reg){
  uint8_t value = 0;
  spi_transaction_t t = {
    .flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA,
    .length = 16,
    .tx_data = {(reg << 1) | 0x80, value},
  };
  spi_device_polling_transmit(gyroHandle, &t);
  value = t.rx_data[1];
  return value;
}

uint8_t accel_read_reg(accel_reg_e reg) {
  spi_transaction_t t = {
    .flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA,
    .length = 24,
    .tx_data = { (uint8_t)(reg | 0x80), 0x00, 0x00 },
  };
  spi_device_polling_transmit(accelHandle, &t);
  return t.rx_data[2];
}

void readAccel(float* x, float* y, float* z) {
  uint8_t tx[8] = { ACC_X_LSB | 0x80 };
  uint8_t rx[8] = {0};
  spi_transaction_t t = {
    .length = 8 * 8,
    .tx_buffer = tx,
    .rx_buffer = rx,
  };
  ESP_ERROR_CHECK(spi_device_polling_transmit(accelHandle, &t));
  // rx[0] = ignored, rx[1] = dummy, data starts at rx[2]
  *x = ACCEL_TO_mG((int16_t)((rx[3] << 8) | rx[2]));
  *y = ACCEL_TO_mG((int16_t)((rx[5] << 8) | rx[4]));
  *z = ACCEL_TO_mG((int16_t)((rx[7] << 8) | rx[6]));
}

void readGyro(float* x, float* y, float* z) {
  uint8_t tx[7] = { RATE_X_LSB | 0x80 };
  uint8_t rx[7] = {0};
  spi_transaction_t t = {
    .length = 7 * 8,
    .tx_buffer = tx,
    .rx_buffer = rx,
  };
  ESP_ERROR_CHECK(spi_device_polling_transmit(gyroHandle, &t));
  // rx[0] = ignored, no dummy byte on the gyro, data starts at rx[1]
  *x = GYRO_TO_DPS((int16_t)((rx[2] << 8) | rx[1]));
  *y = GYRO_TO_DPS((int16_t)((rx[4] << 8) | rx[3]));
  *z = GYRO_TO_DPS((int16_t)((rx[6] << 8) | rx[5]));
}