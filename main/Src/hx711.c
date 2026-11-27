#include "hx711.h"
static uint8_t D_Pin = 0;

esp_err_t hx711_init(uint8_t sck_pin, uint8_t data_pin)
{
    //Data Pin Configuration Configuration as INPUT
    gpio_config_t config;
    config.pin_bit_mask = (1 <<  data_pin);
    config.mode = GPIO_MODE_INPUT;
    config.intr_type = GPIO_INTR_DISABLE;
    config.pull_down_en = GPIO_PULLDOWN_DISABLE;
    config.pull_up_en = GPIO_PULLUP_DISABLE;
    if(gpio_config(&config) == ESP_OK)
    {
        D_Pin = data_pin;
        ESP_LOGI("HX711","GPIO Data pin successfully Initialized!");
        return ESP_OK;
    }
    else{
        ESP_LOGE("HX711","GPIO Data pin Initialization Unsuccessfull!");
        return ESP_FAIL;
    }
}

bool hx711_ready()
{
    return gpio_get_level((gpio_num_t)D_Pin);
}