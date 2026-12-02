idf_component_register(SRCS "ems_platform.c"
                       INCLUDE_DIRS include
                       REQUIRES ems_core esp_timer esp_driver_gpio
                       PRIV_REQUIRES freertos esp_system)
