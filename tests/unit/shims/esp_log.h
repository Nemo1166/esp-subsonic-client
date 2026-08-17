/* 宿主测试用的 esp_log.h shim（丢弃日志） */
#pragma once

#define ESP_LOGE(tag, ...) do { } while (0)
#define ESP_LOGW(tag, ...) do { } while (0)
#define ESP_LOGI(tag, ...) do { } while (0)
#define ESP_LOGD(tag, ...) do { } while (0)