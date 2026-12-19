#include "hsd.h"
#include "driver/i2c_master.h"
#include "esp_log.h"

// Technically, this is the driver for the GPIO expander, but that feeds the HSD directly, so we're referring to it as HSD
// Driver for the MCP23008 GPIO Expander

static i2c_master_bus_handle_t hsd_i2c_bus_handle;
static i2c_master_dev_handle_t hsd_handle;
static uint8_t outputs;
static const char* TAG = "hsd";
// MCP23008 Register addresses:
enum hsdReg_e {
  IODIR,    // IO direction, 1 = input
  IPOL,
  GPINTEN,
  DEFVAL,
  INTCON,
  IOCON,
  GPPU,
  INTF,
  INTCAP,
  GPIO,
  OLAT,
};

void hsd_init(){
  i2c_master_get_bus_handle(I2C_NUM_0,&hsd_i2c_bus_handle);
  i2c_device_config_t hsd_cfg = {
    .dev_addr_length = I2C_ADDR_BIT_LEN_7,
    .device_address = 0b0100000,
    .scl_speed_hz = 100 * 1000,
  };
  ESP_ERROR_CHECK(i2c_master_bus_add_device(hsd_i2c_bus_handle, &hsd_cfg, &hsd_handle));

  uint8_t tx_data[] = {IODIR,0};
  // set all pins to output
  i2c_master_transmit(hsd_handle, tx_data,sizeof(tx_data), -1);
}

uint8_t getHSDPins(){
  uint8_t reg = OLAT;
  uint8_t value;
  esp_err_t err = i2c_master_transmit_receive(hsd_handle,&reg,sizeof(reg),&value,sizeof(value),10);
  if(err != ESP_OK){
    ESP_LOGE(TAG, "HSD i2c read failed!");
  } else{
    outputs = value;
  }
  // on a failed read this is the last value successfully read
  return outputs;
}

void setAllHSD(uint8_t pinMask){
  uint8_t tx_data[] = {GPIO, pinMask};
  esp_err_t err = i2c_master_transmit(hsd_handle,tx_data,sizeof(tx_data),10);
  if(err != ESP_OK){
    ESP_LOGE(TAG, "HSD i2c transmit failed! Error %d",err);
  }
}