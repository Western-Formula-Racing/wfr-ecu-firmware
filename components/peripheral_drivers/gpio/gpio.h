#pragma once
#include <stdbool.h>
#include "config.h"

#define NUM_GPIO_OUTPUTS 4
#define NUM_GPIO_INPUTS (2 + NUM_GPIO_OUTPUTS) // because we read-back every output as an input

void gpio_init();

void readAllGpio(bool gpioStates[ECUGPIO_MAX]);