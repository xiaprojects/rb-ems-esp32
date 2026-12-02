idf_component_register(SRCS "ems_store.c"
                       INCLUDE_DIRS include
                       REQUIRES ems_core ems_platform
                       PRIV_REQUIRES freertos)
