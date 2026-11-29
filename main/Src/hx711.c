#include "hx711.h"
#define SAMPLE_COUNT 50
#define DISCARD_SAMPLE_COUNT  5
static esp_err_t hx711_gpio_init();

static esp_err_t hx711_spi_bus_init();

static esp_err_t hx711_spi_device_init(void);

esp_err_t hx711_wait_ready(uint32_t timeout_ms);

static esp_err_t hx711_spi_read(uint8_t *data);

static int32_t hx711_sign_extend(uint32_t raw_data);
static esp_err_t hx711_read_average(double *average);

static uint8_t d_data_pin = 0;
static uint8_t serial_clock = 0;
static double tare_offset = 0;
static double calibration_factor = 0.0;


static spi_device_handle_t spi_handle = {0};

esp_err_t hx711_init(uint8_t sck_pin, uint8_t data_pin)
{
    esp_err_t ret;
    ESP_RETURN_ON_FALSE(GPIO_IS_VALID_GPIO(data_pin),
                    ESP_ERR_INVALID_ARG,
                    "HX711", "Invalid data pin");

    ESP_RETURN_ON_FALSE(GPIO_IS_VALID_OUTPUT_GPIO(sck_pin),
                        ESP_ERR_INVALID_ARG,
                        "HX711", "Invalid clock pin");

    ESP_RETURN_ON_FALSE(sck_pin != data_pin,
                        ESP_ERR_INVALID_ARG,
                        "HX711", "GPIO pins cannot be the same");
    d_data_pin = data_pin;
    serial_clock = sck_pin;

    ESP_RETURN_ON_ERROR(hx711_gpio_init(),
                        "HX711", "GPIO initialization failed");

    ESP_RETURN_ON_ERROR(hx711_spi_bus_init(),
                        "HX711", "SPI bus initialization failed");

    ESP_GOTO_ON_ERROR(hx711_spi_device_init(),
                      cleanup, "HX711",
                      "SPI device initialization failed");

    ESP_LOGI("HX711", "HX711 initialized successfully");

    return ESP_OK;

cleanup:
    spi_bus_free(SPI2_HOST);
    return ret;
}




bool hx711_ready()
{
    return gpio_get_level((gpio_num_t)d_data_pin) == 0;
}


esp_err_t hx711_read_raw(int32_t *raw_data)
{
    ESP_RETURN_ON_FALSE(raw_data != NULL,
                        ESP_ERR_INVALID_ARG,
                        "HX711", "Invalid output pointer");

    ESP_RETURN_ON_FALSE(spi_handle != NULL,
                        ESP_ERR_INVALID_STATE,
                        "HX711", "Driver not initialized");

    uint8_t data[3] = {0};

    ESP_RETURN_ON_ERROR(hx711_wait_ready(1000),
                        "HX711", "Data ready timeout");

    ESP_RETURN_ON_ERROR(hx711_spi_read(data),
                        "HX711", "SPI read failed");

    uint32_t raw = ((uint32_t)data[0] << 16) |
                   ((uint32_t)data[1] << 8)  |
                   ((uint32_t)data[2]);

    *raw_data = hx711_sign_extend(raw);

    return ESP_OK;
}


esp_err_t hx711_wait_ready(uint32_t timeout_ms)
{
    ESP_RETURN_ON_FALSE(spi_handle != NULL,
                        ESP_ERR_INVALID_STATE,
                        "HX711", "Driver not initialized");

    int64_t start_time = esp_timer_get_time();

    int64_t timeout_us = (int64_t)timeout_ms * 1000;

    while (!hx711_ready())
    {
        if ((esp_timer_get_time() - start_time) >= timeout_us)
        {
            return ESP_ERR_TIMEOUT;
        }

        vTaskDelay(1);
    }

    return ESP_OK;
}

esp_err_t hx711_tare(void)
{
    double average = 0.0;

    ESP_RETURN_ON_ERROR(
        hx711_read_average(&average),
        "HX711", "Tare averaging failed");

    tare_offset = average;

    ESP_LOGI("HX711", "Tare offset: %.2f",
             tare_offset);

    return ESP_OK;
}

esp_err_t hx711_save_calibration(void)
{
    nvs_handle_t handle;

    esp_err_t ret = nvs_open("hx711",
                             NVS_READWRITE,
                             &handle);

    if (ret != ESP_OK)
    {
        return ret;
    }

    ret = nvs_set_blob(handle,
                       "cal_factor",
                       &calibration_factor,
                       sizeof(calibration_factor));

    if (ret == ESP_OK)
    {
        ret = nvs_commit(handle);
    }

    nvs_close(handle);

    if (ret == ESP_OK)
    {
        ESP_LOGI("HX711",
                 "Calibration factor saved: %.6f",
                 calibration_factor);
    }

    return ret;
}

esp_err_t hx711_load_calibration(void)
{
    nvs_handle_t handle;

    esp_err_t ret = nvs_open("hx711",
                             NVS_READONLY,
                             &handle);

    if (ret != ESP_OK)
    {
        return ret;
    }

    double factor = 0.0;
    size_t size = sizeof(factor);

    ret = nvs_get_blob(handle,
                       "cal_factor",
                       &factor,
                       &size);

    nvs_close(handle);

    if (ret != ESP_OK)
    {
        return ret;
    }

    if (size != sizeof(factor) ||
        !isfinite(factor) ||
        factor == 0.0)
    {
        return ESP_ERR_INVALID_STATE;
    }

    calibration_factor = factor;

    ESP_LOGI("HX711",
             "Calibration factor loaded: %.6f",
             calibration_factor);

    return ESP_OK;
}


esp_err_t hx711_calibrate(double known_weight_g)
{
    ESP_RETURN_ON_FALSE(
        isfinite(known_weight_g) && known_weight_g > 0.0,
        ESP_ERR_INVALID_ARG,
        "HX711", "Invalid calibration weight");

    double loaded_average = 0.0;

    ESP_RETURN_ON_ERROR(
        hx711_read_average(&loaded_average),
        "HX711", "Calibration averaging failed");

    double factor =
        (loaded_average - tare_offset) / known_weight_g;

    ESP_RETURN_ON_FALSE(
        isfinite(factor) && factor != 0.0,
        ESP_ERR_INVALID_STATE,
        "HX711", "Invalid calibration factor");

    calibration_factor = factor;

    ESP_LOGI("HX711", "Tare offset: %.2f",
             tare_offset);

    ESP_LOGI("HX711", "Loaded ADC Average: %.2f",
             loaded_average);

    ESP_LOGI("HX711", "Known Weight: %.2f g",
             known_weight_g);

    ESP_LOGI("HX711", "Calibration Factor: %.6f",
             calibration_factor);

    return ESP_OK;
}

esp_err_t hx711_convert_to_grams(int32_t raw_value,
                               double *weight_g)
{
    ESP_RETURN_ON_FALSE(
        weight_g != NULL,
        ESP_ERR_INVALID_ARG,
        "HX711", "Invalid output pointer");

    ESP_RETURN_ON_FALSE(
        isfinite(calibration_factor) &&
        calibration_factor != 0.0,
        ESP_ERR_INVALID_STATE,
        "HX711", "Calibration not performed");

    *weight_g = ((double)raw_value - tare_offset)
                / calibration_factor;

    return ESP_OK;
}

//Private Function 
static esp_err_t hx711_gpio_init()
{
    gpio_config_t config;
    config.pin_bit_mask = (1ULL <<  d_data_pin);
    config.mode = GPIO_MODE_INPUT;
    config.intr_type = GPIO_INTR_DISABLE;
    config.pull_down_en = GPIO_PULLDOWN_DISABLE;
    config.pull_up_en = GPIO_PULLUP_DISABLE;
    if(gpio_config(&config) == ESP_OK)
    {
        ESP_LOGI("HX711","GPIO Data pin successfully Initialized!");
        return ESP_OK;
    }
    else{
        ESP_LOGE("HX711","GPIO Data pin Initialization Unsuccessfull!");
        return ESP_FAIL;
    }
}


static esp_err_t hx711_spi_bus_init()
{
    spi_bus_config_t spi_config = {0};
    spi_config.miso_io_num = d_data_pin;
    spi_config.sclk_io_num = serial_clock;
    spi_config.mosi_io_num = -1;
    spi_config.quadwp_io_num = -1;
    spi_config.quadhd_io_num = -1;
    spi_config.data4_io_num = -1;
    spi_config.data5_io_num = -1;
    spi_config.data6_io_num = -1;
    spi_config.data7_io_num = -1;

    esp_err_t ret = spi_bus_initialize(SPI2_HOST, &spi_config, SPI_DMA_DISABLED);

    if (ret == ESP_OK)
    {
        ESP_LOGI("HX711", "SPI initialized successfully");
        return ESP_OK;
    }
    else
    {
        ESP_LOGE("HX711", "Error: %s", esp_err_to_name(ret));
        return ESP_FAIL;
    }
}

static esp_err_t hx711_spi_device_init(void)
{
    spi_device_interface_config_t device_config = {0};
        device_config.address_bits = 0;
        device_config.clock_source = SPI_CLK_SRC_DEFAULT;
        device_config.clock_speed_hz = 500000;
        device_config.command_bits = 0;
        device_config.cs_ena_posttrans = 0;
        device_config.cs_ena_pretrans = 0;
        device_config.dummy_bits = 0;
        device_config.duty_cycle_pos = 0;
        device_config.post_cb = NULL;
        device_config.pre_cb = NULL;
        device_config.mode = 1;
        device_config.input_delay_ns = 100;
        device_config.queue_size = 1;
        device_config.flags = 0;
        device_config.spics_io_num = -1;
        esp_err_t return_value = spi_bus_add_device(SPI2_HOST,&device_config, &spi_handle);
        if(return_value == ESP_OK)
        {
            ESP_LOGI("HX711", "SPI Device Added Successfully!");
            return ESP_OK;
        }
        else
        {
            ESP_LOGE("HX711","Error: %s", esp_err_to_name(return_value) );
            return ESP_FAIL;
        }

}


static esp_err_t hx711_spi_read(uint8_t *data)
{
    spi_transaction_t values = {0};
    values.addr = 0;
    values.length = 25;
    values.rxlength =24;
    values.tx_buffer = NULL;
    values.flags = SPI_TRANS_USE_RXDATA;
    esp_err_t ret = spi_device_polling_transmit(spi_handle, &values);
    if(ret == ESP_OK)
    {
        ESP_LOGI("HX711", "SPI POLLING TRANSMIT SUCCESSFULL");
        ESP_LOGI("HX711", "RX Data: %02X %02X %02X",
        values.rx_data[0],
        values.rx_data[1],
        values.rx_data[2]);
        //data = values.rx_data;
        memcpy(data, values.rx_data, 3);
        return ESP_OK;
    }
    else
    {
        ESP_LOGE("HX711", "Polling Transmit Error: %s", esp_err_to_name(ret));
        return ESP_FAIL;
    }

}

static int32_t hx711_sign_extend(uint32_t raw_data)
{
    // Ensure only the lower 24 bits are used
    raw_data &= 0x00FFFFFF;

    // Check the sign bit (bit 23)
    if (raw_data & 0x00800000)
    {
        raw_data |= 0xFF000000;
    }

    return (int32_t)raw_data;
}

static esp_err_t hx711_read_average(double *average)
{
    ESP_RETURN_ON_FALSE(
        average != NULL,
        ESP_ERR_INVALID_ARG,
        "HX711", "Invalid average pointer");

    int32_t raw_value = 0;
    int64_t sum = 0;

    /* Discard initial samples */
    for (int i = 0; i < DISCARD_SAMPLE_COUNT; i++)
    {
        ESP_RETURN_ON_ERROR(
            hx711_read_raw(&raw_value),
            "HX711", "Discard sample read failed");
    }

    /* Collect samples for averaging */
    for (int i = 0; i < SAMPLE_COUNT; i++)
    {
        ESP_RETURN_ON_ERROR(
            hx711_read_raw(&raw_value),
            "HX711", "ADC sample read failed");

        sum += raw_value;
    }

    *average = (double)sum / SAMPLE_COUNT;

    return ESP_OK;
}