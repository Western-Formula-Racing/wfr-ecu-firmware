idf_component_register( SRCS "telemetry.c"
                        INCLUDE_DIRS "." "../../include"
                        REQUIRES ecudata esp_driver_usb_serial_jtag
)
