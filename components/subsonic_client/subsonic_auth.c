/*
 * subsonic_auth.c - 认证参数生成（salt / token）
 * salt = 随机字母数字串（>=6 字符）；token = md5(password + salt)，小写 hex。
 * 见 docs/api.md §2.2（官方示例：password="sesame"、salt="c19b2d" -> token=26719a1196d2a940705a59634eb18eab）。
 */
#include "subsonic_priv.h"

#include <string.h>
#include "esp_random.h"
#include "mbedtls/md5.h"

static const char s_salt_pool[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";

void subsonic_auth_generate_salt(char *out, size_t out_size)
{
    size_t n = SUBSONIC_SALT_LEN;
    if (n >= out_size) {
        n = out_size > 0 ? out_size - 1 : 0;
    }
    for (size_t i = 0; i < n; i++) {
        out[i] = s_salt_pool[esp_random() % (sizeof(s_salt_pool) - 1)];
    }
    if (out_size > 0) {
        out[n] = '\0';
    }
}

esp_err_t subsonic_auth_generate_token(const char *password, const char *salt,
                                       char *out, size_t out_size)
{
    if (password == NULL || salt == NULL || out == NULL || out_size < SUBSONIC_TOKEN_SIZE) {
        return ESP_ERR_INVALID_ARG;
    }

    mbedtls_md5_context ctx;
    unsigned char digest[16];
    int ret;

    mbedtls_md5_init(&ctx);
    ret = mbedtls_md5_starts(&ctx);
    if (ret == 0) {
        ret = mbedtls_md5_update(&ctx, (const unsigned char *)password, strlen(password));
    }
    if (ret == 0) {
        ret = mbedtls_md5_update(&ctx, (const unsigned char *)salt, strlen(salt));
    }
    if (ret == 0) {
        ret = mbedtls_md5_finish(&ctx, digest);
    }
    mbedtls_md5_free(&ctx);

    if (ret != 0) {
        return ESP_FAIL;
    }

    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        out[i * 2] = hex[digest[i] >> 4];
        out[i * 2 + 1] = hex[digest[i] & 0x0f];
    }
    out[32] = '\0';
    return ESP_OK;
}