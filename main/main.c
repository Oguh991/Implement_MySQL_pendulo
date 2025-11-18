#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "mpu6050.h"
#include "i2cdev.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_system.h"
#include "esp_http_client.h"
#include "cJSON.h"
#define I2C_MASTER_SDA_IO 6
#define I2C_MASTER_SCL_IO 7

#define WIFI_SSID      "Casa"
#define WIFI_PASS      "984034594"
#define SERVER_URL     "http://192.168.0.137:5000/leituras"

static EventGroupHandle_t wifi_event_group;
const int WIFI_CONNECTED_BIT = BIT0;
static const char* TAG = "PENDULO";

// Wi-Fi event handler
static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                              int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT) {
        switch(event_id) {
            case WIFI_EVENT_STA_START:
                ESP_LOGI(TAG, "WiFi started, connecting...");
                esp_wifi_connect();
                break;
            case WIFI_EVENT_STA_DISCONNECTED:
                ESP_LOGI(TAG, "WiFi disconnected, retrying...");
                esp_wifi_connect();
                break;
            default:
                break;
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

void wifi_init_sta(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL));

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "wifi_init_sta finished.");

    xEventGroupWaitBits(wifi_event_group, WIFI_CONNECTED_BIT, false, true, portMAX_DELAY);
    ESP_LOGI(TAG, "Connected to SSID:%s", WIFI_SSID);
}

void enviar_dados_http(float anguloX, float anguloY, float anguloZ, float temp) {
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "angulacao_x", anguloX);
    cJSON_AddNumberToObject(root, "angulacao_y", anguloY);
    cJSON_AddNumberToObject(root, "angulacao_z", anguloZ);
    cJSON_AddNumberToObject(root, "temperatura", temp);

    char *post_data = cJSON_PrintUnformatted(root);

    esp_http_client_config_t config = {
        .url = SERVER_URL,
        .method = HTTP_METHOD_POST,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, post_data, strlen(post_data));

    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Dados enviados! Código HTTP = %d", esp_http_client_get_status_code(client));
    } else {
        ESP_LOGE(TAG, "Erro ao enviar dados: %s", esp_err_to_name(err));
    }

    esp_http_client_cleanup(client);
    cJSON_Delete(root);
    free(post_data);
}

void app_main(void)
{
    wifi_init_sta();

    i2cdev_init();
    mpu6050_dev_t dev = {0};
    mpu6050_init_desc(&dev, 0x68, 0, I2C_MASTER_SDA_IO, I2C_MASTER_SCL_IO);
    mpu6050_init(&dev);
    printf("MPU6050 inicializado!\n");

    while (1) {
        mpu6050_acceleration_t accel;
        mpu6050_rotation_t gyro;
        float temp;

        mpu6050_get_acceleration(&dev, &accel);
        mpu6050_get_rotation(&dev, &gyro);
        mpu6050_get_temperature(&dev, &temp);

        float anguloX = atan2(accel.y, accel.z) * 180 / M_PI;
        float anguloY = atan2(-accel.x, sqrt(accel.y * accel.y + accel.z * accel.z)) * 180 / M_PI;
        float anguloZ = gyro.z;

        printf("Angulos -> X: %.2f°, Y: %.2f°, Z: %.2f° | Temp: %.2f°C\n", anguloX, anguloY, anguloZ, temp);

        enviar_dados_http(anguloX, anguloY, anguloZ, temp);

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}