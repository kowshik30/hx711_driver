#include <stdio.h>
#include "hx711.h"

void app_main(void)
{
    int count = 0;
    if(hx711_init(0,1) == ESP_OK)
    {
        ESP_LOGI("Main", "HX711 Init Sucessfully");
    }
    else
    {
        ESP_LOGE("Main", "HX711 Init UNSucessfully");
    }
    while(hx711_ready())
    {
        count += 1;
        ESP_LOGI("Main", "Count: %d", count);
    }
}
