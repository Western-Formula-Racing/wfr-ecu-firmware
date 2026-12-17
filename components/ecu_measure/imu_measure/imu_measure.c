#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "peripheral_drivers.h"
#include "imu_measure.h"
#include "ecudata.h"
#include "config.h"
#include "esp_log.h"

static const char* TAG = "imu_measure";

void imuMeasureTask(void* pxParams){
  // Read accel and gyro once per specified period
  imuData_t localData;

  TickType_t previous_wake = xTaskGetTickCount();
  while(1){
    // read IMU, convert to mG and deg/s
    readAccel(&localData.accelX, &localData.accelY, &localData.accelZ);
    readGyro(&localData.gyroX, &localData.gyroY, &localData.gyroZ);
    // post local data to global data
    setImuData(localData);
    // wait until next cycle
    if( xTaskDelayUntil(&previous_wake,pdMS_TO_TICKS(TASK_INTERVAL_IMU_MS)) == pdFALSE){
      ESP_LOGE(TAG, "Task Delayed!");
    }
  }
}
