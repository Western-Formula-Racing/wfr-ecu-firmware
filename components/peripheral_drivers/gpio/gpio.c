#include "esp_log.h"
#include "driver/gpio.h"
#include "gpio.h"
#include "config.h"

static const char* TAG = "gpio";

//map pins in order of gpio enum for easy lookup
static uint8_t pinMap[ECUGPIO_MAX] = {PIN_FRONT_REAR,PIN_TEST,PIN_LED,PIN_5VIO_1,PIN_5VIO_2,PIN_5VIO_3};

void gpio_init(){
  gpio_config_t gpioOutputs = {
    .mode = GPIO_MODE_INPUT_OUTPUT,
    .intr_type = GPIO_INTR_DISABLE,
    .pin_bit_mask = (1ULL<<PIN_LED) | (1ULL<<PIN_5VIO_3),
  };
  gpio_config_t gpioInputs = {
    .mode = GPIO_MODE_INPUT,
    .intr_type = GPIO_INTR_DISABLE,
    .pull_up_en = GPIO_PULLUP_ENABLE,
    .pin_bit_mask = (1ULL<<PIN_FRONT_REAR) | (1ULL<<PIN_TEST) | (1ULL<<PIN_5VIO_1) | (1ULL<<PIN_5VIO_2),
  };

  ESP_LOGI(TAG,"Initializing GPIO Outputs");
  ESP_ERROR_CHECK(gpio_config(&gpioOutputs));

  ESP_LOGI(TAG,"Initializing GPIO Inputs");
  ESP_ERROR_CHECK(gpio_config(&gpioInputs));
  ESP_LOGI(TAG, "Dumping GPIO Config:");
  gpio_dump_io_configuration(stdout, (1ULL<<PIN_LED) | (1ULL<<PIN_5VIO_1) | (1ULL<<PIN_5VIO_2) | (1ULL<<PIN_5VIO_3) | (1ULL<<PIN_FRONT_REAR) | (1ULL<<PIN_TEST));
}

void readAllGpio(bool gpioStates[ECUGPIO_MAX]){
  for(int i=0;i<ECUGPIO_MAX;i++){
    gpioStates[i] = gpio_get_level(pinMap[i]);
  }
}