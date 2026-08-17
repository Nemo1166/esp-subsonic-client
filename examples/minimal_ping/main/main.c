#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "subsonic_client.h"

static const char *TAG = "ping";

static void run_ping(subsonic_client_handle_t c, const char *label)
{
    esp_err_t err = subsonic_ping(c);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "%s: OK", label);
    } else if (err == ESP_FAIL) {
        subsonic_error_t serr;
        if (subsonic_client_get_last_error(c, &serr) == ESP_OK) {
            ESP_LOGE(TAG, "%s: server error code=%d msg=%s", label, serr.code, serr.message);
        } else {
            ESP_LOGE(TAG, "%s: response parse failed", label);
        }
    } else {
        ESP_LOGE(TAG, "%s: %s", label, esp_err_to_name(err));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "subsonic_client minimal_ping example");

    subsonic_client_config_t cfg = {
        .server = CONFIG_EXAMPLE_SERVER,
        .username = CONFIG_EXAMPLE_USERNAME,
        .password = CONFIG_EXAMPLE_PASSWORD,
        .api_key = CONFIG_EXAMPLE_API_KEY,
        .client_name = CONFIG_EXAMPLE_CLIENT_NAME,
        .api_version = CONFIG_EXAMPLE_API_VERSION,
        .timeout_ms = CONFIG_EXAMPLE_TIMEOUT_MS,
    };

    subsonic_client_handle_t c = NULL;
    esp_err_t err = subsonic_client_init(&cfg, &c);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "init failed: %s", esp_err_to_name(err));
        return;
    }

    run_ping(c, "ping");

    subsonic_client_deinit(c);
    ESP_LOGI(TAG, "done");
}