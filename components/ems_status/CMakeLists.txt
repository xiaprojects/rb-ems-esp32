idf_component_register(SRCS "ems_status.c"
                       INCLUDE_DIRS include
                       REQUIRES ems_core ems_platform ems_store ems_link
                       PRIV_REQUIRES freertos esp_driver_gpio)
