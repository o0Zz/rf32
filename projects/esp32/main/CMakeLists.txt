# The library component is named after the repository folder (EXTRA_COMPONENT_DIRS in ../CMakeLists.txt).
get_filename_component(rf32_component "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
get_filename_component(rf32_component "${rf32_component}" NAME)

idf_component_register(SRCS "main.cpp" "led.cpp" "network.cpp" "mqtt_link.cpp" "web.cpp" INCLUDE_DIRS "."
                       REQUIRES ${rf32_component} driver esp_driver_uart esp_driver_usb_serial_jtag
                                esp_wifi esp_netif esp_event nvs_flash lwip esp_timer
                                esp_http_server mqtt app_update esp_app_format esp_driver_rmt
                                spi_flash esp_partition mbedtls)
