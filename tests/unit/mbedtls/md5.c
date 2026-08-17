/*
 * 宿主测试用独立 MD5 实现（RFC 1321 算法，公共领域）。
 * 固件侧使用 mbedtls MD5；此处提供独立实现，用于交叉验证
 * subsonic_auth 的 password+salt 拼接与 hex 输出逻辑。
 */
#include "mbedtls/md5.h"

#include <string.h>

static uint32_t rotl(uint32_t x, int n)
{
    return (x << n) | (x >> (32 - n));
}

static uint32_t F(uint32_t x, uint32_t y, uint32_t z) { return (x & y) | (~x & z); }
static uint32_t G(uint32_t x, uint32_t y, uint32_t z) { return (x & z) | (y & ~z); }
static uint32_t H(uint32_t x, uint32_t y, uint32_t z) { return x ^ y ^ z; }
static uint32_t I(uint32_t x, uint32_t y, uint32_t z) { return y ^ (x | ~z); }

static void md5_block(uint32_t state[4], const unsigned char block[64])
{
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t x[16];
    for (int i = 0; i < 16; i++) {
        x[i] = (uint32_t)block[i * 4] | ((uint32_t)block[i * 4 + 1] << 8) |
               ((uint32_t)block[i * 4 + 2] << 16) | ((uint32_t)block[i * 4 + 3] << 24);
    }

#define R1(a, b, c, d, k, s, t) \
    a = b + rotl(a + F(b, c, d) + x[k] + (uint32_t)(t), s)
#define R2(a, b, c, d, k, s, t) \
    a = b + rotl(a + G(b, c, d) + x[k] + (uint32_t)(t), s)
#define R3(a, b, c, d, k, s, t) \
    a = b + rotl(a + H(b, c, d) + x[k] + (uint32_t)(t), s)
#define R4(a, b, c, d, k, s, t) \
    a = b + rotl(a + I(b, c, d) + x[k] + (uint32_t)(t), s)

    R1(a, b, c, d, 0, 7, 0xd76aa478); R1(d, a, b, c, 1, 12, 0xe8c7b756);
    R1(c, d, a, b, 2, 17, 0x242070db); R1(b, c, d, a, 3, 22, 0xc1bdceee);
    R1(a, b, c, d, 4, 7, 0xf57c0faf); R1(d, a, b, c, 5, 12, 0x4787c62a);
    R1(c, d, a, b, 6, 17, 0xa8304613); R1(b, c, d, a, 7, 22, 0xfd469501);
    R1(a, b, c, d, 8, 7, 0x698098d8); R1(d, a, b, c, 9, 12, 0x8b44f7af);
    R1(c, d, a, b, 10, 17, 0xffff5bb1); R1(b, c, d, a, 11, 22, 0x895cd7be);
    R1(a, b, c, d, 12, 7, 0x6b901122); R1(d, a, b, c, 13, 12, 0xfd987193);
    R1(c, d, a, b, 14, 17, 0xa679438e); R1(b, c, d, a, 15, 22, 0x49b40821);

    R2(a, b, c, d, 1, 5, 0xf61e2562); R2(d, a, b, c, 6, 9, 0xc040b340);
    R2(c, d, a, b, 11, 14, 0x265e5a51); R2(b, c, d, a, 0, 20, 0xe9b6c7aa);
    R2(a, b, c, d, 5, 5, 0xd62f105d); R2(d, a, b, c, 10, 9, 0x02441453);
    R2(c, d, a, b, 15, 14, 0xd8a1e681); R2(b, c, d, a, 4, 20, 0xe7d3fbc8);
    R2(a, b, c, d, 9, 5, 0x21e1cde6); R2(d, a, b, c, 14, 9, 0xc33707d6);
    R2(c, d, a, b, 3, 14, 0xf4d50d87); R2(b, c, d, a, 8, 20, 0x455a14ed);
    R2(a, b, c, d, 13, 5, 0xa9e3e905); R2(d, a, b, c, 2, 9, 0xfcefa3f8);
    R2(c, d, a, b, 7, 14, 0x676f02d9); R2(b, c, d, a, 12, 20, 0x8d2a4c8a);

    R3(a, b, c, d, 5, 4, 0xfffa3942); R3(d, a, b, c, 8, 11, 0x8771f681);
    R3(c, d, a, b, 11, 16, 0x6d9d6122); R3(b, c, d, a, 14, 23, 0xfde5380c);
    R3(a, b, c, d, 1, 4, 0xa4beea44); R3(d, a, b, c, 4, 11, 0x4bdecfa9);
    R3(c, d, a, b, 7, 16, 0xf6bb4b60); R3(b, c, d, a, 10, 23, 0xbebfbc70);
    R3(a, b, c, d, 13, 4, 0x289b7ec6); R3(d, a, b, c, 0, 11, 0xeaa127fa);
    R3(c, d, a, b, 3, 16, 0xd4ef3085); R3(b, c, d, a, 6, 23, 0x04881d05);
    R3(a, b, c, d, 9, 4, 0xd9d4d039); R3(d, a, b, c, 12, 11, 0xe6db99e5);
    R3(c, d, a, b, 15, 16, 0x1fa27cf8); R3(b, c, d, a, 2, 23, 0xc4ac5665);

    R4(a, b, c, d, 0, 6, 0xf4292244); R4(d, a, b, c, 7, 10, 0x432aff97);
    R4(c, d, a, b, 14, 15, 0xab9423a7); R4(b, c, d, a, 5, 21, 0xfc93a039);
    R4(a, b, c, d, 12, 6, 0x655b59c3); R4(d, a, b, c, 3, 10, 0x8f0ccc92);
    R4(c, d, a, b, 10, 15, 0xffeff47d); R4(b, c, d, a, 1, 21, 0x85845dd1);
    R4(a, b, c, d, 8, 6, 0x6fa87e4f); R4(d, a, b, c, 15, 10, 0xfe2ce6e0);
    R4(c, d, a, b, 6, 15, 0xa3014314); R4(b, c, d, a, 13, 21, 0x4e0811a1);
    R4(a, b, c, d, 4, 6, 0xf7537e82); R4(d, a, b, c, 11, 10, 0xbd3af235);
    R4(c, d, a, b, 2, 15, 0x2ad7d2bb); R4(b, c, d, a, 9, 21, 0xeb86d391);

#undef R1
#undef R2
#undef R3
#undef R4

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
}

void mbedtls_md5_init(mbedtls_md5_context *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
}

void mbedtls_md5_free(mbedtls_md5_context *ctx)
{
    (void)ctx;
}

int mbedtls_md5_starts(mbedtls_md5_context *ctx)
{
    ctx->state[0] = 0x67452301u;
    ctx->state[1] = 0xefcdab89u;
    ctx->state[2] = 0x98badcfeu;
    ctx->state[3] = 0x10325476u;
    ctx->total[0] = 0;
    ctx->total[1] = 0;
    return 0;
}

int mbedtls_md5_update(mbedtls_md5_context *ctx, const unsigned char *input, size_t ilen)
{
    size_t left = (ctx->total[0] >> 3) & 0x3f;
    uint64_t bitlen = (uint64_t)ctx->total[0] | ((uint64_t)ctx->total[1] << 32);
    bitlen += (uint64_t)ilen << 3;
    ctx->total[0] = (uint32_t)bitlen;
    ctx->total[1] = (uint32_t)(bitlen >> 32);

    if (left && ilen >= (64 - left)) {
        memcpy(ctx->buffer + left, input, 64 - left);
        md5_block(ctx->state, ctx->buffer);
        input += 64 - left;
        ilen -= 64 - left;
        left = 0;
    }
    while (ilen >= 64) {
        md5_block(ctx->state, input);
        input += 64;
        ilen -= 64;
    }
    if (ilen > 0) {
        memcpy(ctx->buffer + left, input, ilen);
    }
    return 0;
}

int mbedtls_md5_finish(mbedtls_md5_context *ctx, unsigned char output[16])
{
    size_t left = (ctx->total[0] >> 3) & 0x3f;
    size_t padlen = (left < 56) ? (56 - left) : (120 - left);
    uint64_t bitlen = (uint64_t)ctx->total[0] | ((uint64_t)ctx->total[1] << 32);

    unsigned char pad[64];
    memset(pad, 0, sizeof(pad));
    pad[0] = 0x80;
    if (padlen >= 64) {
        mbedtls_md5_update(ctx, pad, 64);
        padlen -= 64;
    }
    mbedtls_md5_update(ctx, pad, padlen);

    unsigned char lenbuf[8];
    for (int i = 0; i < 8; i++) {
        lenbuf[i] = (unsigned char)(bitlen >> (8 * i));
    }
    mbedtls_md5_update(ctx, lenbuf, 8);

    for (int i = 0; i < 4; i++) {
        output[i * 4] = (unsigned char)(ctx->state[i]);
        output[i * 4 + 1] = (unsigned char)(ctx->state[i] >> 8);
        output[i * 4 + 2] = (unsigned char)(ctx->state[i] >> 16);
        output[i * 4 + 3] = (unsigned char)(ctx->state[i] >> 24);
    }
    return 0;
}