#include <stdarg.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "telemetry.h"
#include "config.h"
#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "ecudata.h"

static const char* TAG = "telemetry";
static adcData_t localAdcData;
static gpioData_t localGpioData;
static bmsData_t localBmsData;
static imuData_t localImuData;
static hsdData_t localHsdData;
static ecuState_t localStateData;



static int usbLogVprintf(const char* fmt, va_list args){
  char line[256];
  int len = vsnprintf(line, sizeof(line), fmt, args);
  if(len <= 0) return len;
  if(len >= sizeof(line)) len = sizeof(line) - 1;   // truncated
  return usb_serial_jtag_write_bytes(line, len, pdMS_TO_TICKS(10));
}

void initTelemetry(){
  usb_serial_jtag_driver_config_t usbCfg = {
    .tx_buffer_size = 4096,
    .rx_buffer_size = 256,
  };
  usb_serial_jtag_driver_install(&usbCfg);
  esp_log_set_vprintf(usbLogVprintf);
}

// snprintf onto the end of buf. offset reaches size if the data didn't fit.
static void tpAppend(char* buf, size_t size, size_t* offset, const char* fmt, ...){
  if(*offset >= size) return;
  va_list args;
  va_start(args, fmt);
  int len = vsnprintf(buf + *offset, size - *offset, fmt, args);
  va_end(args);
  if(len > 0) *offset += len;
}

static void sendTeleplot100ms(){
  static char t_buf[2048];
  static const char* const gpioNames[ECUGPIO_MAX] = {
    [ECUGPIO_FRONT_REAR]  = "FRONT_REAR",
    [ECUGPIO_PIN_TEST]    = "TEST",
    [ECUGPIO_PIN_LED]     = "LED",
    [ECUGPIO_PIN_5VIO_1]  = "5VIO_1",
    [ECUGPIO_PIN_5VIO_2]  = "5VIO_2",
    [ECUGPIO_PIN_5VIO_3]  = "5VIO_3",
  };
  size_t offset = 0;

  getAdcData(&localAdcData);
  getHsdData(&localHsdData);
  getImuData(&localImuData);
  getGpioData(&localGpioData);
  getEcuState(&localStateData);

  // ADC Data
  for(int i = 0; i < ADC_NUM_CHANNELS; i++){
    tpAppend(t_buf, sizeof(t_buf), &offset, ">ADC%d,ADCs:%.3f\n", i, localAdcData.adcVoltages[i]);
  }
  // HSD Status
  const bool* hsd = isFrontEcu ? localHsdData.front_hsd : localHsdData.rear_hsd;
  for(int i = 0; i < 8; i++){
    tpAppend(t_buf, sizeof(t_buf), &offset, ">HSD%d,HSDs:%d\n", i + 1, hsd[i]);
  }
  // IMU Data
  tpAppend(t_buf, sizeof(t_buf), &offset, ">accelX,Accelerometer:%.3f\n>accelY,Accelerometer:%.3f\n>accelZ,Accelerometer:%.3f\n",
           localImuData.accelX, localImuData.accelY, localImuData.accelZ);
  tpAppend(t_buf, sizeof(t_buf), &offset, ">gyroX,Gyro:%.3f\n>gyroY,Gyro:%.3f\n>gyroZ,Gyro:%.3f\n",
           localImuData.gyroX, localImuData.gyroY, localImuData.gyroZ);
  // GPIOs
  for(int i = 0; i < ECUGPIO_MAX; i++){
    tpAppend(t_buf, sizeof(t_buf), &offset, ">%s,GPIOs:%d\n", gpioNames[i], localGpioData.gpioStates[i]);
  }
  // State info
  if(isFrontEcu){
    tpAppend(t_buf, sizeof(t_buf), &offset, ">state,ECU State:%s|t\n", localStateData.state == ECU_STATE_IDLE ? "Idle" : "RTD");
    tpAppend(t_buf, sizeof(t_buf), &offset, ">throttle_percent:%.1f\n", localStateData.throttle_percent);
    tpAppend(t_buf, sizeof(t_buf), &offset, ">torque_request:%.2f\n", localStateData.torque_request);
    tpAppend(t_buf, sizeof(t_buf), &offset, ">apps_plausible,ECU State:%d|t\n", localStateData.apps_plausible ? "True" : "False");
    tpAppend(t_buf, sizeof(t_buf), &offset, ">inverter_enable,ECU State:%d|t\n", localStateData.inverter_enable ? "True" : "False");
  }

  if (offset > 0 && offset < sizeof(t_buf)) {
    usb_serial_jtag_write_bytes(t_buf, offset, pdMS_TO_TICKS(10));
  } else{
    ESP_LOGE(TAG,"Teleplot 100ms Buffer Exceeded!");
  }
}

void telemetryTask(void* pvParameters){
  TickType_t last_wake = xTaskGetTickCount();
  uint8_t count = 0;
  TaskStatus_t *stats_buf;
  TickType_t runtime;
  volatile uint16_t numTasks;
  numTasks = uxTaskGetNumberOfTasks();
  stats_buf = pvPortMalloc(numTasks * sizeof(TaskStatus_t));
  // init teleplot dashboard
  if(isFrontEcu){
    printf(">ECU: Front|t\n");
  } else{
    printf(">ECU: Rear|t\n");
  }
  while(1){

    // send every 10ms

    // send every 100ms
    if (count % 10 == 0){
      sendTeleplot100ms();
    }
    // send every 1s
    if(count>100){
      uxTaskGetSystemState(stats_buf, numTasks,&runtime);
      for(int i = 0; i<numTasks;i++){
        printf(">%s, task residencies:%.2f %%|t\n",stats_buf[i].pcTaskName,((float)stats_buf[i].ulRunTimeCounter/(float)runtime)*100);
      }
      count = 0;
    }
    count++;
    // wait until next cycle
    vTaskDelayUntil(&last_wake,pdMS_TO_TICKS(10));
  }
}

void startTelemetryTask(){
  BaseType_t ok = xTaskCreate(telemetryTask,
              "telemetry",
              4096,
              NULL,
              configMAX_PRIORITIES-TELEMETRYTASK_PRIORITY,
              NULL
              );
  ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK:ESP_ERR_NO_MEM);
}