idf_component_register(SRCS "link_manager.c" "link_usb.c" "link_wifi.c" "link_ble.c"
                       INCLUDE_DIRS include
                       REQUIRES ems_core ems_platform ems_store
                       PRIV_REQUIRES freertos esp_driver_usb_serial_jtag esp_wifi esp_netif esp_event esp_http_client nvs_flash json bt)
