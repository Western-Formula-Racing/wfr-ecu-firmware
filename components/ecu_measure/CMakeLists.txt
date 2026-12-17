idf_component_register(
    SRCS
        "adc_measure/adc_measure.c"
        "gpio_measure/gpio_measure.c"
        "imu_measure/imu_measure.c"
        "hsd_task/hsd_task.c"
        "ecu_measure.c"
    INCLUDE_DIRS "." "adc_measure" "gpio_measure" "imu_measure" "../../include" "hsd_task"
    REQUIRES peripheral_drivers ecudata
)
