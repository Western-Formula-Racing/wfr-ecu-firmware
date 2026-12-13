idf_component_register( SRCS "statemachine.c"
                        INCLUDE_DIRS "." "../../include"
                        REQUIRES ecudata esp_driver_gpio throttle esp_log
)