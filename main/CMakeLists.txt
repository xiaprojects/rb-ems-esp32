idf_component_register(SRCS "app_main.c"
                       INCLUDE_DIRS "."
                       REQUIRES ems_core ems_platform ems_store ems_status ems_tc ems_adc ems_rpm
                                ems_discrete ems_link
                       PRIV_REQUIRES joltwallet__littlefs esp_app_format app_update nvs_flash
                       EMBED_TXTFILES "${PROJECT_DIR}/config/ems.json")

# Config partition image, built from config/ (REQ-CFG-103)
littlefs_create_partition_image(storage ${PROJECT_DIR}/config FLASH_IN_PROJECT)
