#include <math.h>
#include <stdlib.h>
#include "throttle.h"
#include "nvs_flash.h"
#include "esp_partition.h"
#include "config.h"
#include "esp_log.h"

static apps_cal_t calibration;
static const char* TAG = "throttle";

void pedals_init(){
  nvs_flash_init();
  pullAppsCalibration();
}

esp_err_t saveAppsCal(const apps_cal_t *cal) {
    nvs_handle_t h;
    esp_err_t err = nvs_open("throttle", NVS_READWRITE, &h);
    if (err != ESP_OK) return err;

    err = nvs_set_blob(h, "apps_cal", cal, sizeof(*cal));
    if (err == ESP_OK) err = nvs_commit(h);   // needed to ensure it's persisted

    nvs_close(h);
    return err;
}

esp_err_t loadAppsCal(apps_cal_t *cal) {
    nvs_handle_t h;
    esp_err_t err = nvs_open("throttle", NVS_READONLY, &h);
    if (err != ESP_OK) return err;   // NOT_FOUND if nothing was ever saved

    apps_cal_t tmp;
    size_t len = sizeof(tmp);
    err = nvs_get_blob(h, "apps_cal", &tmp, &len);
    nvs_close(h);

    if (err != ESP_OK) return err;
    if (len != sizeof(tmp)) return ESP_ERR_INVALID_SIZE;

    *cal = tmp;
    return ESP_OK;
}

void pullAppsCalibration(){
  ESP_LOGI(TAG, "Loading APPS Calibration from NVS");
  esp_err_t success = loadAppsCal(&calibration);
  ESP_LOGI(TAG, "APPS calibration loaded %s", success == ESP_OK ? "successfully!": "unsuccessfully :(");
}

bool calculateThrottle(float apps1, float apps2, float* throttle_percent){
  //normalize sensors to 0-100%
  float apps1_percent = 100.f*(apps1-calibration.apps1_min)/(calibration.apps1_max - calibration.apps1_min);
  float apps2_percent = 100.f*(apps2-calibration.apps2_min)/(calibration.apps2_max - calibration.apps2_min);
  // limit to 0-100%
  apps1_percent = fminf(fmaxf(apps1_percent, 0.f), 100.f);
  apps2_percent = fminf(fmaxf(apps2_percent, 0.f), 100.f);

  *throttle_percent = (apps1_percent + apps2_percent)/2.f;
  //check for sensor agreement within X%
  if(fabsf(apps1_percent - apps2_percent) > APPS_AGREEMENT_PERCENT){
    return 0;
  }
  //check for out of range values
  if(apps1 < calibration.apps1_min || apps1 > calibration.apps1_max){
    return 0;
  }
  if(apps2 < calibration.apps2_min || apps2 > calibration.apps2_max){
    return 0;
  }
  return 1;
}