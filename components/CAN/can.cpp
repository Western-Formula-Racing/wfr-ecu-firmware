#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "ecudata.h"
#include "can/WFRCanModule.hpp"
#include "can.h"
#include "config.h"

static const char* TAG = "CAN";

static CanStack gCanStack;

// Send a message and log if it fails. Logs are rate-limited so a dead bus doesn't flood the console.
template <typename T>
static void canSend(const T& msg){
  static uint32_t failCount = 0;
  CanError err = gCanStack.can().send(msg);
  if(err != CanError::Ok){
    if((failCount++ % 100) == 0){
      ESP_LOGE(TAG, "CAN send failed (err=%d, %lu total)", static_cast<int>(err), (unsigned long)failCount);
    }
  }
}

bool can_init(void){
  CanStackConfig config;
  config.platform     = CanPlatform::EspTwai;
  if(isFrontEcu){
    config.module       = CanModule::MODULE_FRONT_ECU;  // identity of THIS node (must match ownership.yaml)
  } else{
    config.module       = CanModule::MODULE_REAR_ECU;  // identity of THIS node (must match ownership.yaml)
  }
  config.txPin        = PIN_CAN_TX;
  config.rxPin        = PIN_CAN_RX;
  config.bitrate      = CAN_BITRATE;
  config.rxQueueDepth = CAN_RX_QUEUE_DEPTH;
  //filter important to recieve messages
  if(isFrontEcu){
    config.rxFilter.add(CanMessageId::CAN_MSG_MOBO_PACKSTATUS);
    config.rxFilter.add(CanMessageId::CAN_MSG_VCU_APPS_AUTOCALIBRATE);
    config.rxFilter.add(CanMessageId::CAN_MSG_VCU_APPS_CALIBRATION);
  } else{
    config.rxFilter.add(CanMessageId::CAN_MSG_VCU_PDM_REAR_CMD);
  }
  gCanStack = CanStack::create(config);
  if(!gCanStack.isValid()){
    ESP_LOGE(TAG, "Failed to create CAN stack");
    return false;
  }
  if(!gCanStack.start()){
    ESP_LOGE(TAG, "Failed to start CAN stack");
    return false;
  }
  return true;
}

// Blocks up to CAN_RX_TIMEOUT_MS waiting for a frame, decodes it and writes it to the
// internal state cache under mutex. Other tasks read it through gCanStack.can().snapshot().
void canRxTask(void* pvParameters){
  // The cache is several KB, so keep the copy on the heap instead of this task's stack.
  CanStateCache* state = new CanStateCache();
  TickType_t lastSnapshot = xTaskGetTickCount();
  bmsData_t canBmsData;
  hsdData_t canHsdData;

  while(true){
    gCanStack.can().receiveAnyAndUpdate(CAN_RX_TIMEOUT_MS);

    // runs every TASK_INTERVAL_CAN_SNAPSHOT ms
    if((xTaskGetTickCount() - lastSnapshot) >= pdMS_TO_TICKS(TASK_INTERVAL_CAN_SNAPSHOT)){
      lastSnapshot = xTaskGetTickCount();
      *state = gCanStack.can().snapshot();
      // front ECU rx
      if(isFrontEcu){
        //copy bms data
        if(getBmsData(&canBmsData)){
          canBmsData.bmsState = state->mOBOPackStatus.bMSState;
          canBmsData.HVActive = state->mOBOPackStatus.gPIOHVACT;
          canBmsData.soc = state->mOBOPackStatus.sOC;
          canBmsData.IMDState = state->mOBOPackStatus.gPIOIMD;
          canBmsData.AMSState = state->mOBOPackStatus.gPIOAMS;
          setBmsData(canBmsData);
          //update dashboard lights
          if(getHsdData(&canHsdData)){
            canHsdData.front_hsd[HVPLIGHT_HSD_PIN] = canBmsData.HVActive;
            canHsdData.front_hsd[IMDLIGHT_HSD_PIN] = !canBmsData.IMDState;
            canHsdData.front_hsd[AMSLIGHT_HSD_PIN] = !canBmsData.AMSState;
          }
        }
      } else{
        // rear ECU rx
        if(getHsdData(&canHsdData)){
          canHsdData.rear_hsd[0] = state->vCUPDMRearCmd.rearCmdHSD1;
          canHsdData.rear_hsd[1] = state->vCUPDMRearCmd.rearCmdHSD2;
          canHsdData.rear_hsd[2] = state->vCUPDMRearCmd.rearCmdHSD3;
          canHsdData.rear_hsd[3] = state->vCUPDMRearCmd.rearCmdHSD4;
          canHsdData.rear_hsd[4] = state->vCUPDMRearCmd.rearCmdHSD5;
          canHsdData.rear_hsd[5] = state->vCUPDMRearCmd.rearCmdHSD6;
          canHsdData.rear_hsd[6] = state->vCUPDMRearCmd.rearCmdHSD7;
          canHsdData.rear_hsd[7] = state->vCUPDMRearCmd.rearCmdHSD8;
          setHsdData(canHsdData);
        }
      }
    }
  }
}

void canTxTask(void* pvParameters){
  TickType_t previous_wake = xTaskGetTickCount();
  uint8_t count = 0;
  adcData_t canAdcData;
  imuData_t canImuData;
  ecuState_t canStateData;
  hsdData_t canHsdData;
  while(true){
    count++;
    // 10ms messages
    if(isFrontEcu){
      // inverter torque command
      if(getEcuState(&canStateData)){
        M192CommandMessage invCommandmsg{};
        invCommandmsg.vCUINVTorqueCommand = canStateData.torque_request;
        invCommandmsg.vCUINVDirectionCommand = 1;
        invCommandmsg.vCUINVInverterEnable = canStateData.inverter_enable;
        invCommandmsg.vCUINVInverterDischarge = 0;
        invCommandmsg.vCUINVSpeedModeEnable = 0;
        invCommandmsg.vCUINVTorqueLimitCommand = TORQUE_LIMIT_NM;
        canSend(invCommandmsg);
      }
    }
    if(count%10 == 0){
      //100ms messages
      //copy IMU Data (accel + gyro)
      if(getImuData(&canImuData)){
        if(isFrontEcu){
          VCUFrontIMU1Message fimu1msg{};
          fimu1msg.frontAccelX = canImuData.accelX;
          fimu1msg.frontAccelY = canImuData.accelY;
          fimu1msg.frontAccelZ = canImuData.accelZ;
          canSend(fimu1msg);
          VCUFrontIMU2Message fimu2msg{};
          fimu2msg.frontGyroX = canImuData.gyroX;
          fimu2msg.frontGyroY = canImuData.gyroY;
          fimu2msg.frontGyroZ = canImuData.gyroZ;
          canSend(fimu2msg);
        } else{
          VCURearIMU1Message rimu1msg{};
          rimu1msg.rearAccelX = canImuData.accelX;
          rimu1msg.rearAccelY = canImuData.accelY;
          rimu1msg.rearAccelZ = canImuData.accelZ;
          canSend(rimu1msg);
          VCURearIMU2Message rimu2msg{};
          rimu2msg.rearGyroX = canImuData.gyroX;
          rimu2msg.rearGyroY = canImuData.gyroY;
          rimu2msg.rearGyroZ = canImuData.gyroZ;
          canSend(rimu2msg);
        }
      }
      //copy ADC Data
      if(getAdcData(&canAdcData)){
        if(isFrontEcu){
          VCUFrontSensors1Message fs1msg{};
          VCUFrontSensors2Message fs2msg{};
          VCUFrontSensors3Message fs3msg{};
          VCUFrontSensors4Message fs4msg{};
          fs1msg.frontA1 = canAdcData.adcVoltages[0];
          fs1msg.frontA2 = canAdcData.adcVoltages[1];
          fs1msg.frontA3 = canAdcData.adcVoltages[2];
          fs1msg.frontA4 = canAdcData.adcVoltages[3];
          fs2msg.frontA5 = canAdcData.adcVoltages[4];
          fs2msg.frontA6 = canAdcData.adcVoltages[5];
          fs2msg.frontA7 = canAdcData.adcVoltages[6];
          fs2msg.frontA8 = canAdcData.adcVoltages[7];
          fs3msg.frontA9 = canAdcData.adcVoltages[8];
          fs3msg.frontA10 = canAdcData.adcVoltages[9];
          fs3msg.frontA11 = canAdcData.adcVoltages[10];
          fs3msg.frontA12 = canAdcData.adcVoltages[11];
          fs4msg.frontA13 = canAdcData.adcVoltages[12];
          fs4msg.frontA14 = canAdcData.adcVoltages[13];
          canSend(fs1msg);
          canSend(fs2msg);
          canSend(fs3msg);
          canSend(fs4msg);
        } else{
          VCURearSensors1Message rs1msg{};
          VCURearSensors2Message rs2msg{};
          VCURearSensors3Message rs3msg{};
          VCURearSensors4Message rs4msg{};
          rs1msg.rearA1 = canAdcData.adcVoltages[0];
          rs1msg.rearA2 = canAdcData.adcVoltages[1];
          rs1msg.rearA3 = canAdcData.adcVoltages[2];
          rs1msg.rearA4 = canAdcData.adcVoltages[3];
          rs2msg.rearA5 = canAdcData.adcVoltages[4];
          rs2msg.rearA6 = canAdcData.adcVoltages[5];
          rs2msg.rearA7 = canAdcData.adcVoltages[6];
          rs2msg.rearA8 = canAdcData.adcVoltages[7];
          rs3msg.rearA9 = canAdcData.adcVoltages[8];
          rs3msg.rearA10 = canAdcData.adcVoltages[9];
          rs3msg.rearA11 = canAdcData.adcVoltages[10];
          rs3msg.rearA12 = canAdcData.adcVoltages[11];
          rs4msg.rearA13 = canAdcData.adcVoltages[12];
          rs4msg.rearA14 = canAdcData.adcVoltages[13];
          canSend(rs1msg);
          canSend(rs2msg);
          canSend(rs3msg);
          canSend(rs4msg);
        }
      }
      if(getHsdData(&canHsdData) && isFrontEcu){
        VCUPDMRearCmdMessage rearhsdcommand = {};
        rearhsdcommand.rearCmdHSD1 = canHsdData.rear_hsd[0];
        rearhsdcommand.rearCmdHSD2 = canHsdData.rear_hsd[1];
        rearhsdcommand.rearCmdHSD3 = canHsdData.rear_hsd[2];
        rearhsdcommand.rearCmdHSD4 = canHsdData.rear_hsd[3];
        rearhsdcommand.rearCmdHSD5 = canHsdData.rear_hsd[4];
        rearhsdcommand.rearCmdHSD6 = canHsdData.rear_hsd[5];
        rearhsdcommand.rearCmdHSD7 = canHsdData.rear_hsd[6];
        rearhsdcommand.rearCmdHSD8 = canHsdData.rear_hsd[7];
        canSend(rearhsdcommand);
      }
    }
    if(count >= 100) count = 0;
    vTaskDelayUntil(&previous_wake, pdMS_TO_TICKS(TASK_INTERVAL_CAN_TX));
  }
}

void can_rx_cb(const CanFrame& frame, void* ctx){
  const MessageDefinition* def = getMessageDefinitionByCanId(frame.id);
  if(def == nullptr) return;
  switch(def->msg){
    case CanMessageId::CAN_MSG_VCU_APPS_AUTOCALIBRATE : {
      VCUAPPSAUTOCALIBRATEMessage msg{};
    }
    default:{

    }
  }
}

void startCanTasks(){
  BaseType_t ok = xTaskCreate(canRxTask,
              "can_rx",
              4096,
              NULL,
              configMAX_PRIORITIES-CANRXTASK_PRIORITY,
              NULL
              );
  ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK:ESP_ERR_NO_MEM);
  ok = xTaskCreate(canTxTask,
              "can_tx",
              4096,
              NULL,
              configMAX_PRIORITIES-CANTXTASK_PRIORITY,
              NULL
              );
  ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK:ESP_ERR_NO_MEM);
}