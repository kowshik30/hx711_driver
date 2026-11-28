#include <stdio.h>
#include <inttypes.h>
#include "hx711.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "Main";

void app_main(void)
{
    int32_t raw_data = 0;

    esp_err_t ret = hx711_init(0, 1);

    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "HX711 initialization failed: %s",
                 esp_err_to_name(ret));
        return;
    }

    ESP_LOGI(TAG, "HX711 initialized successfully");

    while (1)
    {
        ret = hx711_read_raw(&raw_data);

        if (ret == ESP_OK)
        {
            ESP_LOGI(TAG, "Raw ADC Value: %" PRId32, raw_data);
        }
        else
        {
            ESP_LOGE(TAG, "HX711 read failed: %s",
                     esp_err_to_name(ret));
        }

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}