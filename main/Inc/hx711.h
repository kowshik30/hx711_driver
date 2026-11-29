#pragma once
#include "nvs.h"
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include <math.h>
#include "esp_check.h"
#include "esp_log.h"
#include <stdint.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/spi_master.h"
#include "driver/spi_common.h"
#include "esp_timer.h"


esp_err_t hx711_init(uint8_t sck_pin, uint8_t data_pin);
esp_err_t hx711_save_calibration(void);
esp_err_t hx711_load_calibration(void);

bool hx711_ready(void);

esp_err_t hx711_wait_ready(uint32_t timeout_ms);

esp_err_t hx711_read_raw(int32_t *raw_data);

esp_err_t hx711_tare(void);

esp_err_t hx711_convert_to_grams(int32_t raw_value,
                               double *weight_g);

esp_err_t hx711_calibrate(double known_weight_g);

esp_err_t hx711_set_gain(uint8_t gain);

esp_err_t hx711_power_down(void);

esp_err_t hx711_power_up(void);

esp_err_t hx711_deinit(void);

