idf_component_register(
    SRCS
        "main.c"
        "Src/hx711.c"

    INCLUDE_DIRS
        "."
        "${CMAKE_CURRENT_LIST_DIR}/Inc"

    PRIV_REQUIRES
        driver esp_timer nvs_flash
)