/* 认证单元测试：官方示例向量 + salt/token 生成 */
#include "test.h"
#include "subsonic_priv.h"

#include <ctype.h>
#include <string.h>

static int is_hex_lower(const char *s, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) {
            return 0;
        }
    }
    return 1;
}

void test_auth(void)
{
    printf("[test_auth]\n");

    /* 官方示例向量：password="sesame" salt="c19b2d" -> 26719a1196d2a940705a59634eb18eab */
    char token[33];
    CHECK(subsonic_auth_generate_token("sesame", "c19b2d", token, sizeof(token)) == ESP_OK);
    CHECK_STR_EQ(token, "26719a1196d2a940705a59634eb18eab");

    /* 与独立 MD5 参考实现交叉验证（此处 MD5 为测试自带实现，非固件 mbedtls） */
    char token2[33];
    CHECK(subsonic_auth_generate_token("nemo", "abcdef12", token2, sizeof(token2)) == ESP_OK);
    /* md5("nemoabcdef12") 期望值由 Python 预计算 */
    CHECK_STR_EQ(token2, "20298c9664227f76c05e19a32cad7691");

    /* token 为 32 位小写 hex */
    CHECK(strlen(token) == 32);
    CHECK(is_hex_lower(token, 32));

    /* 参数校验 */
    CHECK(subsonic_auth_generate_token(NULL, "abc", token, sizeof(token)) == ESP_ERR_INVALID_ARG);
    CHECK(subsonic_auth_generate_token("p", NULL, token, sizeof(token)) == ESP_ERR_INVALID_ARG);
    CHECK(subsonic_auth_generate_token("p", "s", NULL, sizeof(token)) == ESP_ERR_INVALID_ARG);
    CHECK(subsonic_auth_generate_token("p", "s", token, 16) == ESP_ERR_INVALID_ARG);

    /* salt：长度 >=6、字母数字、NUL 结尾 */
    for (int i = 0; i < 100; i++) {
        char salt[SUBSONIC_SALT_SIZE];
        subsonic_auth_generate_salt(salt, sizeof(salt));
        CHECK(strlen(salt) == SUBSONIC_SALT_LEN);
        for (size_t j = 0; j < strlen(salt); j++) {
            if (!isalnum((unsigned char)salt[j])) {
                CHECK(0);
                break;
            }
        }
        /* 生成的 salt 可被 token 计算接受 */
        char t[33];
        CHECK(subsonic_auth_generate_token("pw", salt, t, sizeof(t)) == ESP_OK);
        CHECK(strlen(t) == 32);
    }

    /* 每次调用 salt 应不同（确定性 shim 下至少不是同一串） */
    char s1[SUBSONIC_SALT_SIZE], s2[SUBSONIC_SALT_SIZE];
    subsonic_auth_generate_salt(s1, sizeof(s1));
    subsonic_auth_generate_salt(s2, sizeof(s2));
    CHECK(strcmp(s1, s2) != 0);
}