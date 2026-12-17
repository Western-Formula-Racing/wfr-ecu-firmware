#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ecu_measure.h"
#include "config.h"

void startAdcTask(){
  BaseType_t ok = xTaskCreate(adcMeasureTask,
              "adc_measure",
              2048,
              NULL,
              configMAX_PRIORITIES-ADCTASK_PRIORITY,
              NULL
              );
  ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK:ESP_ERR_NO_MEM);
}

void startGpioTask(){
  BaseType_t ok = xTaskCreate(gpioMeasureTask,
              "gpio_measure",
              2048,
              NULL,
              configMAX_PRIORITIES-GPIOTASK_PRIORITY,
              NULL
              );
  ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK:ESP_ERR_NO_MEM);
}

void startImuTask(){
  BaseType_t ok = xTaskCreate(imuMeasureTask,
              "imu_measure",
              2048,
              NULL,
              configMAX_PRIORITIES-IMUTASK_PRIORITY,
              NULL
              );
  ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK:ESP_ERR_NO_MEM);
}

void startHsdTask(){
BaseType_t ok = xTaskCreate(hsd_task,
              "gpio_measure",
              2048,
              NULL,
              configMAX_PRIORITIES-HSDTASK_PRIORITY,
              NULL
              );
  ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK:ESP_ERR_NO_MEM);
}