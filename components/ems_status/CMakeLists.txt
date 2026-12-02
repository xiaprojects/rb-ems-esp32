idf_component_register(SRCS "ems_status.c"
                       INCLUDE_DIRS include
                       REQUIRES ems_core ems_platform
                       PRIV_REQUIRES freertos esp_driver_gpio)
