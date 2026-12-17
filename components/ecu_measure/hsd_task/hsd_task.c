#include "freertos/FreeRTOS.h"
#include "hsd_task.h"
#include "esp_log.h"

// GPIO expander bit for each HSD channel: index 0 = HSD1 ... index 7 = HSD8
static const uint8_t hsd_bit[8] = {7, 6, 5, 4, 0, 3, 2, 1};
static const char* TAG = "hsd_task";

void hsd_task(void* pxParams){
  uint8_t current_hsd; // 8-bit mask for current HSD status
  uint8_t mapped_hsd;  // 8-bit mask for 'desired' HSD status
  hsdData_t localData;
  TickType_t previous_wake = xTaskGetTickCount();

  while(1){
    getHsdData(&localData);
    // read back current HSD state
    current_hsd = getHSDPins();
    // map HSD request array
    const bool* request = isFrontEcu ? localData.front_hsd : localData.rear_hsd;
    mapped_hsd = 0;
    for(int i = 0; i < 8; i++){
      mapped_hsd |= request[i] << hsd_bit[i];
    }
    if(current_hsd != mapped_hsd){
      // if mismatch, write new data
      setAllHSD(mapped_hsd);
    }
    // wait until next cycle
    if( xTaskDelayUntil(&previous_wake,pdMS_TO_TICKS(TASK_INTERVAL_GPIO_MS)) == pdFALSE){
      ESP_LOGE(TAG, "Task Delayed!");
    }
  }
}