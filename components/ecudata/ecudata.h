#pragma once
#include <stdbool.h>
#include "peripheral_drivers.h"
#include "config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct{

} rtcData_t;

typedef struct{
  float adcVoltages[14];
} adcData_t;

typedef struct{
  float accelX;
  float accelY;
  float accelZ;
  float gyroX;
  float gyroY;
  float gyroZ;
} imuData_t;

typedef struct{
  bool gpioStates[ECUGPIO_MAX];
} gpioData_t;

typedef struct{
  bool front_hsd[8];
  bool rear_hsd[8]; // read-only on rear ECU, write-only on front ECU
} hsdData_t;

typedef struct{
  bool HVActive;
  bool IMDState;
  bool AMSState;
  float soc;
  int16_t bmsState;
} bmsData_t;

typedef struct{

} inverterData_t;

typedef enum{
  ECU_STATE_IDLE,
  ECU_STATE_RTD,
} ecu_state_e;

typedef struct{
  ecu_state_e state;
  float throttle_percent;
  float torque_request;
  bool  apps_plausible;
  bool  inverter_enable;
} ecuState_t;

typedef struct{
  //GPIO
  gpioData_t gpio;
  //ADC inputs
  adcData_t adc;
  //HSD States
  hsdData_t hsd;
  //RTC data
  rtcData_t rtc;
  //BMS State
  bmsData_t bms;
  //relevant Inverter data
  inverterData_t inverter;
  //IMU Data
  imuData_t imu;
  //ECU State
  ecuState_t ecuState;
} ecuData_t;

// create all data mutexes
void initEcuData(void);

// Each section of Data has its own mutex, the setters and getters make sure no two tasks clash.

bool setGpioData(gpioData_t data);
bool getGpioData(gpioData_t* data);

bool setAdcData(adcData_t data);
bool getAdcData(adcData_t* data);

bool setHsdData(hsdData_t data);
bool getHsdData(hsdData_t* data);

bool setRtcData(rtcData_t data);
bool getRtcData(rtcData_t* data);

bool setBmsData(bmsData_t data);
bool getBmsData(bmsData_t* data);

bool setInverterData(inverterData_t data);
bool getInverterData(inverterData_t* data);

bool setImuData(imuData_t data);
bool getImuData(imuData_t* data);

bool setEcuState(ecuState_t state);
bool getEcuState(ecuState_t* state);

#ifdef __cplusplus
}
#endif
