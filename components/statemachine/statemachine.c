#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "statemachine.h"
#include "ecudata.h"
#include "config.h"
#include "throttle.h"

ecu_state_e ecuState;
static const char* TAG = "statemachine";

void stateTask(void* pvParameters){
  TickType_t previous_wake = xTaskGetTickCount();
  adcData_t localAdcData;
  bmsData_t localBmsData;
  gpioData_t localGpioData;
  hsdData_t localHsdData;
  uint16_t rtdCycles = 0; // number of cycles RTD sequence has been OK for
  bool brakesPlausibilityFault = 0;
  int16_t horn_countdown_ms = 0;

  ecuState_t localStateData = {
    .throttle_percent = 0,
    .torque_request = 0,
    .inverter_enable = 0,
    .apps_plausible = 0,
    .state = ECU_STATE_IDLE
  };
  setEcuState(localStateData);
  while(1){
    // copy data from global data
    getAdcData(&localAdcData);
    getBmsData(&localBmsData);
    getGpioData(&localGpioData);
    getHsdData(&localHsdData);
    getEcuState(&localStateData);
    float averageBrakes = (localAdcData.adcVoltages[ADC_REARBPS] + localAdcData.adcVoltages[ADC_FRONTBPS])/2.f;

    // every cycle, read the pedals and update throttle percent & apps plausibiity
    // by default, apps_plausible = 0.
    localStateData.apps_plausible = 0;
    localStateData.apps_plausible = calculateThrottle(localAdcData.adcVoltages[ADC_APPS1],localAdcData.adcVoltages[ADC_APPS2],&localStateData.throttle_percent);
    // also, double check that the pedals and brakes aren't being held down.
    if((averageBrakes > BRAKE_THRESHOLD_V) && (localStateData.throttle_percent > THROTTLE_THRESHOLD_PERCENT)){
      // if the brakes and throttle are both held, enter "brakes plausibility fault"
      brakesPlausibilityFault = 1;
    }
    if(brakesPlausibilityFault){
      //set apps plausbility to 0 and stay in brakes plausibility fault until the throttle is returned to below 5%
      localStateData.apps_plausible = 0;
      if(localStateData.throttle_percent < 5.f){
        localStateData.apps_plausible = 1;
        brakesPlausibilityFault = 0;
      }
    }
    // also every cycle, turn on the brake light if we're braking
    if(averageBrakes > BRAKE_THRESHOLD_V){
      localHsdData.rear_hsd[BRAKELIGHT_HSD_PIN] = 1;
    } else{
      localHsdData.rear_hsd[BRAKELIGHT_HSD_PIN] = 0;
    }

    switch(localStateData.state){
      case (ECU_STATE_IDLE):
        // constantly set torque request and inverter enable to 0.
        localStateData.inverter_enable = 0;
        localStateData.torque_request = 0;

        // check for RTD sequence: Pack in HV active, RTD button pressed, brakes over threshold
        // if RTD sequence is held, add to a counter. When the counter reaches a threshold, enter RTD. If the RTD sequence ever drops, set counter to 0.
        if((localBmsData.HVActive == 1) && (averageBrakes > BRAKE_THRESHOLD_V) && (localGpioData.gpioStates[ECUGPIO_PIN_5VIO_1] == 0)){
          rtdCycles++;
        } else{
          rtdCycles = 0;
        }
        if((rtdCycles * TASK_INTERVAL_STATE_MS) > (1000*RTD_HELD_THRESHOLD_S)){
          rtdCycles = 0;
          localStateData.state = ECU_STATE_RTD;
          horn_countdown_ms = RTD_HORN_DURATION_S*1000;
          localHsdData.front_hsd[RTDLIGHT_HSD_PIN] = 1;
        }
      break;
      case(ECU_STATE_RTD):
        // check for breaking out of RTD sequence, condition for this is if we ever drop out of HV active, or if we have a CAN timeout or bus failure.
        if(localBmsData.HVActive == 0){
          localStateData.state = ECU_STATE_IDLE;
          localStateData.inverter_enable = 0;
          localStateData.torque_request = 0;
          horn_countdown_ms = 0;
          localHsdData.front_hsd[RTDLIGHT_HSD_PIN] = 0;
          localHsdData.front_hsd[HORN_HSD_PIN] = 0;
        } else{
          // as long as we're in HV active:
          // beep da horn
          if(horn_countdown_ms > 0){
            localHsdData.front_hsd[HORN_HSD_PIN] = 1;
            horn_countdown_ms -= TASK_INTERVAL_STATE_MS;
          } else{
            localHsdData.front_hsd[HORN_HSD_PIN] = 0;
          }
          // drive da car
          localStateData.inverter_enable = 1;
          if(localStateData.apps_plausible){
            localStateData.torque_request = (localStateData.throttle_percent/100.f) * TORQUE_LIMIT_NM;
          } else{
            localStateData.torque_request = 0;
          }
        }
      break;
    }
    // update global data to match local
    setEcuState(localStateData);
    setHsdData(localHsdData);
    if( xTaskDelayUntil(&previous_wake,pdMS_TO_TICKS(TASK_INTERVAL_STATE_MS)) == pdFALSE){
      ESP_LOGE(TAG, "Task Delayed!");
    }
  }
}

void startStateTask(void){
  BaseType_t ok = xTaskCreate(stateTask,
              "state_task",
              4096,
              NULL,
              configMAX_PRIORITIES - STATETASK_PRIORITY,
              NULL);
  ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}


