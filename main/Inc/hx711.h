#pragma once
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include <stdint.h>

esp_err_t hx711_init(uint8_t sck_pin, uint8_t data_pin);
esp_err_t hx711_deinit();
bool hx711_ready();



