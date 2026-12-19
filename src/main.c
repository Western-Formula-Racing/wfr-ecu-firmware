#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "build_info.h"
#include "throttle.h"
#include "ecu_measure.h"
#include "ecudata.h"
#include "statemachine.h"
#include "peripheral_drivers.h"
#include "driver/gpio.h"
#include "config.h"
#include "telemetry.h"
#include "can.h"

__attribute__((used, section(".rodata.build_info")))
const char build_info[] = "BUILDINFO|" BUILD_ID "|" BUILD_USER "|" BUILD_HOST "|" BUILD_TIME;
static const char* TAG = "Main";

bool isFrontEcu = false; // definition for the extern in config.h; set from PIN_FRONT_REAR in app_main

void app_main() {
  vTaskDelay(pdMS_TO_TICKS(2000));
  // init code
  //check whether rear or front ECU
  ESP_LOGI(TAG, "Booting ECU, build id: %s", BUILD_ID);
  ESP_LOGI(TAG, "Checking ECU...");
  gpio_set_direction(PIN_FRONT_REAR,GPIO_MODE_INPUT);
  isFrontEcu = gpio_get_level(PIN_FRONT_REAR);
  ESP_LOGI(TAG, "%s", isFrontEcu ? "Front ECU Detected!" : "Rear ECU Detected!");
  initEcuData();
  initTelemetry();
  // Driver init
  ESP_LOGI(TAG,"Initializing:");
  ESP_LOGI(TAG,"- GPIO");
  gpio_init();
  ESP_LOGI(TAG,"- I2C");
  i2c_init();
  ESP_LOGI(TAG,"- HSD");
  hsd_init();
  ESP_LOGI(TAG,"- SPI");
  spi_init();
  ESP_LOGI(TAG,"- ADC");
  adc_init();
  ESP_LOGI(TAG,"- IMU");
  imu_init();
  if(isFrontEcu){
    ESP_LOGI(TAG,"- NVS Flash");
    pedals_init();
  }
  // start tasks
  ESP_LOGI(TAG, "Starting Tasks:");
  ESP_LOGI(TAG, "- ADC Task");
  startAdcTask();
  ESP_LOGI(TAG, "- GPIO Task");
  startGpioTask();
  ESP_LOGI(TAG, "- IMU Task");
  startImuTask();
  ESP_LOGI(TAG, "- HSD Task");
  startHsdTask();
  ESP_LOGI(TAG, "- CAN Task");
  if(can_init()){
    startCanTasks();
  } else{
    ESP_LOGE(TAG, "CAN Failed to start!");
  }
  if(isFrontEcu){
    ESP_LOGI(TAG, "- State Task");
    startStateTask();
  }
  ESP_LOGI(TAG,"- Telemetry Task");
  startTelemetryTask();
  // main loop
  while(true){
    ESP_LOGI(TAG,"heartbeat.");
    vTaskDelay(pdMS_TO_TICKS(500));
    gpio_set_level(PIN_LED,1);
    vTaskDelay(pdMS_TO_TICKS(500));
    gpio_set_level(PIN_LED,0);
  }
}