idf_component_register(SRCS "ems_tc.c"
                       INCLUDE_DIRS include
                       REQUIRES ems_core ems_platform ems_store
                       PRIV_REQUIRES freertos esp_driver_spi esp_driver_gpio)
