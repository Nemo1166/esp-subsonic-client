/* 宿主测试用的 mbedtls/md5.h shim：仅提供 subsonic_auth 用到的 API 面 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct mbedtls_md5_context {
    uint32_t state[4];
    uint32_t total[2];
    unsigned char buffer[64];
} mbedtls_md5_context;

void mbedtls_md5_init(mbedtls_md5_context *ctx);
void mbedtls_md5_free(mbedtls_md5_context *ctx);
int  mbedtls_md5_starts(mbedtls_md5_context *ctx);
int  mbedtls_md5_update(mbedtls_md5_context *ctx, const unsigned char *input, size_t ilen);
int  mbedtls_md5_finish(mbedtls_md5_context *ctx, unsigned char output[16]);

#ifdef __cplusplus
}
#endif