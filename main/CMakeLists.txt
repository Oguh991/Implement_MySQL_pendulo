idf_component_register(SRCS "main.c"
                      INCLUDE_DIRS "."
                      REQUIRES mpu6050 i2cdev esp_http_client
                               esp_wifi esp_event nvs_flash freertos esp_system 
                               esp_netif wpa_supplicant driver cJSON)
