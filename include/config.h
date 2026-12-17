/**
 * config.h
 * file for hardware definitions and limits used across code, used for tweaking code.
*/
#pragma once

#include <stdbool.h>
#include "driver/gpio.h"

#define ADC_TO_V(x) ((float)(x) * (4.096f / 65535.0f) * 1.25f)

// Thresholds & Settings
#define APPS_AGREEMENT_PERCENT 10
#define BRAKE_THRESHOLD_V 0.2f
#define RTD_HELD_THRESHOLD_S  3       // number of seconds of input for a valid RTD
#define GPIO_DEBOUNCE_SAMPLES 5       // consecutive agreeing samples required to update a gpio value
#define THROTTLE_THRESHOLD_PERCENT 10 // "driving" threshold for apps + brakes test.
#define TORQUE_LIMIT_NM 20            // inverter torque limit
#define RTD_HORN_DURATION_S 2         // seconds to enable the horn after successful RTD

// RTOS-related defines
#define TASK_INTERVAL_STATE_MS 10 // task interval in ms
#define TASK_INTERVAL_ADC_MS 10 // task interval in ms
#define TASK_INTERVAL_HSD_MS 10 // task interval in ms
#define TASK_INTERVAL_GPIO_MS 5 // task interval in ms
#define TASK_INTERVAL_IMU_MS 10 // task interval in ms
#define DATA_MUTEX_TAKE_TIMEOUT_MS 10 // max time to wait to take a data mutex
#define CANRXTASK_PRIORITY  3
#define CANTXTASK_PRIORITY  3
#define STATETASK_PRIORITY  1
#define ADCTASK_PRIORITY    2
#define HSDTASK_PRIORITY    2
#define GPIOTASK_PRIORITY   2
#define IMUTASK_PRIORITY    2
#define TELEMETRYTASK_PRIORITY 5

// CAN stuff
#define TASK_INTERVAL_CAN_TX 10 // CAN transmit period in ms
#define CAN_RX_TIMEOUT_MS 10 // max time the RX task blocks waiting for a frame
#define CAN_BITRATE 500000
#define CAN_RX_QUEUE_DEPTH 32
#define TASK_INTERVAL_CAN_SNAPSHOT 10 // how often the RX task copies the CAN state cache, in ms

// pin definitions

// gpio inputs
#define PIN_FRONT_REAR  GPIO_NUM_3
#define PIN_TEST        GPIO_NUM_47

// gpio outputs
#define PIN_LED         GPIO_NUM_48
#define PIN_5VIO_1      GPIO_NUM_4
#define PIN_5VIO_2      GPIO_NUM_5
#define PIN_5VIO_3      GPIO_NUM_6

#define PIN_CAN_TX GPIO_NUM_16
#define PIN_CAN_RX GPIO_NUM_15

#define PIN_SDA GPIO_NUM_17
#define PIN_SCL GPIO_NUM_7

#define PIN_MOSI GPIO_NUM_38
#define PIN_MISO GPIO_NUM_39
#define PIN_SPICLK GPIO_NUM_40
#define PIN_ADC1_CS GPIO_NUM_41
#define PIN_ADC2_CS GPIO_NUM_42
#define PIN_GYRO_CS GPIO_NUM_21
#define PIN_ACCEL_CS GPIO_NUM_8

#define HORN_HSD_PIN 0
#define AMSLIGHT_HSD_PIN 0
#define IMDLIGHT_HSD_PIN 0
#define RTDLIGHT_HSD_PIN 0
#define HVPLIGHT_HSD_PIN 0
#define BRAKELIGHT_HSD_PIN 0

// global variables
extern bool isFrontEcu;

typedef enum{
  ADC_APPS1 = 8,
  ADC_FRONTBPS = 4,
  ADC_REARBPS = 6,
  ADC_APPS2 = 13,
} frontAdc_e;

typedef enum{
  ADC_REAR,
} rearAdc_e;

typedef enum{
  ECUGPIO_FRONT_REAR,
  ECUGPIO_PIN_TEST,
  ECUGPIO_PIN_LED,
  ECUGPIO_PIN_5VIO_1,
  ECUGPIO_PIN_5VIO_2,
  ECUGPIO_PIN_5VIO_3,
  ECUGPIO_MAX,
} AdcGpio_e;