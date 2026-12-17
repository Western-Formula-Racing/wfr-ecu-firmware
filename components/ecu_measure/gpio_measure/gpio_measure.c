#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "peripheral_drivers.h"
#include "gpio_measure.h"
#include "ecudata.h"
#include "config.h"

static const char* TAG = "gpio_measure";

void gpioMeasureTask(void* pxParams){
  // Read every GPIO once per period and debounce each with a bounded up/down
  // integrator: a high reading counts up, a low reading counts down, clamped to
  // 0..GPIO_DEBOUNCE_SAMPLES. The published value only flips when the integrator
  // reaches a limit, and holds its value in between.
  gpioData_t localData;
  uint8_t integrator[ECUGPIO_MAX];
  bool rawStates[ECUGPIO_MAX];

  // seed from the first reading so inputs are valid immediately at startup
  readAllGpio(rawStates);
  for(int pin=0;pin<ECUGPIO_MAX;pin++){
    localData.gpioStates[pin] = rawStates[pin];
    integrator[pin] = rawStates[pin] ? GPIO_DEBOUNCE_SAMPLES : 0;
  }
  setGpioData(localData);

  TickType_t previous_wake = xTaskGetTickCount();
  while(1){
    // read all GPIOs, then integrate each one
    readAllGpio(rawStates);
    for(int pin=0;pin<ECUGPIO_MAX;pin++){
      if(rawStates[pin]){
        if(integrator[pin] < GPIO_DEBOUNCE_SAMPLES) integrator[pin]++;
      }else{
        if(integrator[pin] > 0) integrator[pin]--;
      }
      if(integrator[pin] == GPIO_DEBOUNCE_SAMPLES){
        localData.gpioStates[pin] = true;
      }else if(integrator[pin] == 0){
        localData.gpioStates[pin] = false;
      }
    }
    // post local data to global data
    setGpioData(localData);
    // wait until next cycle  
    if( xTaskDelayUntil(&previous_wake,pdMS_TO_TICKS(TASK_INTERVAL_GPIO_MS)) == pdFALSE){
      ESP_LOGE(TAG, "Task Delayed!");
    }
  }
}
