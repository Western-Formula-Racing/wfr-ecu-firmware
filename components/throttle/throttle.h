#pragma once
#include <stdbool.h>
#include "esp_err.h"

typedef struct {
  float apps1_min, apps1_max;
  float apps2_min, apps2_max;
} apps_cal_t;

esp_err_t saveAppsCal(const apps_cal_t *cal);
void pullAppsCalibration();
void pedals_init();
bool calculateThrottle(float apps1, float apps2, float* throttle_percent);