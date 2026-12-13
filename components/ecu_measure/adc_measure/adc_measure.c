#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "peripheral_drivers.h"
#include "adc_measure.h"
#include "ecudata.h"
#include "config.h"
#include "esp_log.h"

static const char* TAG = "adc_measure";

void adcMeasureTask(void* pxParams){
  // Measure every ADC input once per specified period
  // TODO: Make this more efficient by measuring them in order in one big burst
  adcData_t localData;

  TickType_t previous_wake = xTaskGetTickCount();
  while(1){
    // read ADCs convert to voltages
    for(int i =0;i<ADC_NUM_CHANNELS;i++){
      localData.adcVoltages[i] =  ADC_TO_V(adc_read_channel(i));
    }
    // post local data to global data
    setAdcData(localData);
    // wait until next cycle
    if( xTaskDelayUntil(&previous_wake,pdMS_TO_TICKS(TASK_INTERVAL_ADC_MS)) == pdFALSE){
      ESP_LOGE(TAG, "Task Delayed!");
    }
  }
}