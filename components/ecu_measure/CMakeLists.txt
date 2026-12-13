idf_component_register(
    SRCS
        "adc_measure/adc_measure.c"
        "gpio_measure/gpio_measure.c"
        "ecu_measure.c"
    INCLUDE_DIRS "." "adc_measure" "gpio_measure" "../../include"
    REQUIRES peripheral_drivers ecudata esp_log
)
