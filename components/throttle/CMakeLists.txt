idf_component_register( SRCS "throttle.c"
                        INCLUDE_DIRS "." "../../include"
                        REQUIRES ecudata
                        PRIV_REQUIRES nvs_flash esp_partition esp_log
)