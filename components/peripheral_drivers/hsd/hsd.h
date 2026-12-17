#pragma once
#include <stdint.h>
#include <stdbool.h>

void hsd_init();
void setAllHSD(uint8_t pinMask);
uint8_t getHSDPins();