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