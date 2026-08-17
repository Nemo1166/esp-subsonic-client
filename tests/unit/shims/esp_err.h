/* 宿主测试用的 esp_err.h shim（值对齐 ESP-IDF） */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t esp_err_t;

#define ESP_OK                 0
#define ESP_FAIL               1
#define ESP_ERR_NO_MEM         0x101
#define ESP_ERR_INVALID_ARG    0x102
#define ESP_ERR_INVALID_STATE  0x103
#define ESP_ERR_INVALID_SIZE   0x104
#define ESP_ERR_TIMEOUT        0x105
#define ESP_ERR_NOT_SUPPORTED  0x106

#ifdef __cplusplus
}
#endif