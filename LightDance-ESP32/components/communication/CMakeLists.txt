idf_component_register(SRCS "wifi.c" "http_handler.c" "http_server.c" "scheduler.c"
                            "pattern.c" "upload.c"
                    INCLUDE_DIRS "include"
                    REQUIRES esp_http_server
                    PRIV_REQUIRES app esp_app_format esp_wifi esp_event esp_netif esp_timer
                                  esp_http_client esp_partition)
