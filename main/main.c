#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <inttypes.h>
#include <math.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "esp_err.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "hx711.h"

#define FILTER_SIZE             10
#define INPUT_SIZE              64
#define WARMUP_TIME_MS          30000
#define STABILIZATION_TIME_MS   3000
#define SAMPLE_DELAY_MS         200

static const char *TAG = "Main";


/* Read user input until Enter is pressed */
static void read_user_input(char *input, size_t size)
{
    size_t index = 0;
    bool overflow = false;

    while (1)
    {
        int ch = getchar();

        if (ch == EOF)
        {
            clearerr(stdin);
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        /* Process input only after pressing Enter */
        if (ch == '\n' || ch == '\r')
        {
            if (index == 0 && !overflow)
            {
                continue;
            }

            printf("\n");
            fflush(stdout);

            if (overflow)
            {
                printf("Input too long. Enter again: ");
                fflush(stdout);

                index = 0;
                overflow = false;
                continue;
            }

            input[index] = '\0';
            return;
        }

        /* Handle backspace */
        else if (ch == '\b' || ch == 127)
        {
            if (index > 0 && !overflow)
            {
                index--;

                printf("\b \b");
                fflush(stdout);
            }
        }

        /* Store input character */
        else if (index < size - 1 && !overflow)
        {
            input[index++] = (char)ch;

            putchar(ch);
            fflush(stdout);
        }

        else
        {
            overflow = true;
        }
    }
}


/* Get known calibration weight from user */
static double get_known_weight(void)
{
    char input[INPUT_SIZE];
    double known_weight_g = 0.0;
    char extra;

    while (1)
    {
        printf("Enter the known weight in grams: ");
        fflush(stdout);

        read_user_input(input, sizeof(input));

        if (sscanf(input, "%lf %c",
                   &known_weight_g, &extra) == 1 &&
            isfinite(known_weight_g) &&
            known_weight_g > 0.0)
        {
            return known_weight_g;
        }

        printf("Invalid weight. Try again.\n");
    }
}


/* Perform tare operation */
static esp_err_t perform_tare(void)
{
    char input[INPUT_SIZE];

    printf("\nRemove all weights from the platform.\n");
    printf("Type 'tare' when the platform is empty.\n");

    while (1)
    {
        printf("> ");
        fflush(stdout);

        read_user_input(input, sizeof(input));

        if (strcmp(input, "tare") == 0)
        {
            break;
        }

        printf("Please enter 'tare'.\n");
    }

    ESP_LOGI(TAG, "Waiting for platform to stabilize...");

    vTaskDelay(pdMS_TO_TICKS(STABILIZATION_TIME_MS));

    ESP_LOGI(TAG, "Calculating tare offset...");

    esp_err_t ret = hx711_tare();

    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Tare failed: %s",
                 esp_err_to_name(ret));

        return ret;
    }

    ESP_LOGI(TAG, "Tare completed successfully");

    return ESP_OK;
}


/* Perform calibration and save factor to NVS */
static esp_err_t perform_calibration(void)
{
    esp_err_t ret;

    printf("\n===== HX711 CALIBRATION =====\n");

    /* Perform tare before calibration */
    ret = perform_tare();

    if (ret != ESP_OK)
    {
        return ret;
    }

    /* Get known weight */
    printf("\nPlace a known weight on the platform.\n");

    double known_weight_g = get_known_weight();

    ESP_LOGI(TAG, "Known weight: %.2f g",
             known_weight_g);

    ESP_LOGI(TAG, "Waiting for weight to stabilize...");

    vTaskDelay(pdMS_TO_TICKS(5000));

    /* Perform calibration */
    ESP_LOGI(TAG, "Calibration started...");

    ret = hx711_calibrate(known_weight_g);

    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Calibration failed: %s",
                 esp_err_to_name(ret));

        return ret;
    }

    ESP_LOGI(TAG, "Calibration completed successfully");

    /* Save calibration factor to NVS */
    ret = hx711_save_calibration();

    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Calibration save failed: %s",
                 esp_err_to_name(ret));

        return ret;
    }

    ESP_LOGI(TAG, "Calibration saved successfully in NVS");

    return ESP_OK;
}


/* Measure weight using averaged ADC samples */
static esp_err_t measure_weight(double *weight_g)
{
    int32_t raw_data = 0;
    int64_t sum = 0;

    esp_err_t ret;

    /* Allow the placed weight to stabilize */
    vTaskDelay(pdMS_TO_TICKS(STABILIZATION_TIME_MS));

    /* Collect ADC samples */
    for (int i = 0; i < FILTER_SIZE; i++)
    {
        ret = hx711_read_raw(&raw_data);

        if (ret != ESP_OK)
        {
            ESP_LOGE(TAG, "HX711 read failed: %s",
                     esp_err_to_name(ret));

            return ret;
        }

        sum += raw_data;

        if (i < FILTER_SIZE - 1)
        {
            vTaskDelay(pdMS_TO_TICKS(SAMPLE_DELAY_MS));
        }
    }

    /* Calculate average ADC value */
    int32_t average_raw = (int32_t)(sum / FILTER_SIZE);

    /* Convert averaged ADC value into grams */
    ret = hx711_convert_to_grams(average_raw, weight_g);

    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Weight conversion failed: %s",
                 esp_err_to_name(ret));

        return ret;
    }

    return ESP_OK;
}


/* Display available commands */
static void display_commands(void)
{
    printf("\n===== HX711 WEIGHING SYSTEM =====\n");
    printf("measure   - Measure weight\n");
    printf("tare      - Reset zero offset\n");
    printf("calibrate - Recalibrate and save to NVS\n");
    printf("help      - Display available commands\n");
    printf("=================================\n");

    fflush(stdout);
}


/* Main application */
void app_main(void)
{
    esp_err_t ret;

    char input[INPUT_SIZE];
    double weight_g = 0.0;

    bool calibration_valid = false;

    /* Initialize NVS */
    ret = nvs_flash_init();

    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "NVS initialization failed: %s",
                 esp_err_to_name(ret));

        return;
    }

    ESP_LOGI(TAG, "NVS initialized successfully");

    /* Initialize HX711 */
    ret = hx711_init(0, 1);

    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "HX711 initialization failed: %s",
                 esp_err_to_name(ret));

        return;
    }

    ESP_LOGI(TAG, "HX711 initialized successfully");

    /*
     * Disable internal HX711 informational logs.
     * Errors and warnings remain enabled.
     */
    esp_log_level_set("HX711", ESP_LOG_WARN);

    /* Warm-up */
    ESP_LOGI(TAG, "Waiting 30 seconds for stabilization...");

    vTaskDelay(pdMS_TO_TICKS(WARMUP_TIME_MS));

    /* Check stored calibration factor */
    ret = hx711_load_calibration();

    if (ret == ESP_OK)
    {
        ESP_LOGI(TAG, "Stored calibration loaded successfully");

        /* Perform fresh tare after power cycle */
        ret = perform_tare();

        if (ret != ESP_OK)
        {
            return;
        }

        calibration_valid = true;
    }

    else if (ret == ESP_ERR_NVS_NOT_FOUND ||
             ret == ESP_ERR_INVALID_STATE ||
             ret == ESP_ERR_NVS_INVALID_LENGTH ||
             ret == ESP_ERR_NVS_TYPE_MISMATCH)
    {
        ESP_LOGW(TAG, "No valid calibration found in NVS");

        printf("\nCalibration is required.\n");
        printf("Type 'calibrate' to start calibration.\n");

        while (!calibration_valid)
        {
            printf("> ");
            fflush(stdout);

            read_user_input(input, sizeof(input));

            if (strcmp(input, "calibrate") == 0)
            {
                ret = perform_calibration();

                if (ret == ESP_OK)
                {
                    calibration_valid = true;
                }
                else
                {
                    printf("Calibration failed. Try again.\n");
                }
            }
            else
            {
                printf("Please enter 'calibrate'.\n");
            }
        }
    }

    else
    {
        ESP_LOGE(TAG, "Calibration load failed: %s",
                 esp_err_to_name(ret));

        return;
    }

    /* Display available commands */
    display_commands();

    /* Command processing loop */
    while (1)
    {
        printf("\n> ");
        fflush(stdout);

        read_user_input(input, sizeof(input));

        /* Measure weight */
        if (strcmp(input, "measure") == 0)
        {
            if (!calibration_valid)
            {
                printf("Calibration required first.\n");
                continue;
            }

            printf("Measuring weight...\n");
            fflush(stdout);

            ret = measure_weight(&weight_g);

            if (ret == ESP_OK)
            {
                printf("Weight: %.2f g\n", weight_g);
                fflush(stdout);
            }
            else
            {
                printf("Weight measurement failed.\n");
            }
        }

        /* Perform tare */
        else if (strcmp(input, "tare") == 0)
        {
            ret = perform_tare();

            if (ret != ESP_OK)
            {
                calibration_valid = false;
                printf("Tare failed. Recalibration required.\n");
            }
        }

        /* Perform manual recalibration */
        else if (strcmp(input, "calibrate") == 0)
        {
            calibration_valid = false;

            ret = perform_calibration();

            if (ret == ESP_OK)
            {
                calibration_valid = true;
            }
            else
            {
                printf("Calibration failed.\n");
            }
        }

        /* Display help */
        else if (strcmp(input, "help") == 0)
        {
            display_commands();
        }

        /* Invalid command */
        else
        {
            printf("Invalid command. Type 'help'.\n");
        }
    }
}