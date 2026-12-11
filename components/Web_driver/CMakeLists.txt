idf_component_register(SRCS "Web_driver.c" "Web_driver_json.c" "Web_driver_cmd.c"
                    INCLUDE_DIRS "include"
                    REQUIRES vfs DataManager
                    PRIV_REQUIRES esp_http_server spiffs json IGN_driver Preferences Storage_driver BOARD_cfg AHRS_driver FlightStateDetector Wifi_driver
                    )
