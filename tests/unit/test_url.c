/* URL 构建单元测试：编码 / 业务参数 / 公共参数 / 完整 URL */
#include "test.h"
#include "subsonic_priv.h"
#include "mbedtls/md5.h"

#include <string.h>

static void make_client(struct subsonic_client *c, int api_key_mode)
{
    memset(c, 0, sizeof(*c));
    c->server = "http://192.168.1.10:4533";
    c->username = "demo";
    c->password = "secret";
    c->api_key = api_key_mode ? "key-123" : NULL;
    c->client_name = "esp_test";
    c->api_version = "1.16.1";
    c->timeout_ms = 5000;
}

/* 从查询串提取参数值（buf 需足够大） */
static const char *get_param(const char *query, const char *name, char *buf, size_t buf_len)
{
    const char *p = query;
    size_t name_len = strlen(name);
    while (*p) {
        const char *amp = strchr(p, '&');
        size_t seg = amp ? (size_t)(amp - p) : strlen(p);
        if (seg >= name_len + 1 && strncmp(p, name, name_len) == 0 && p[name_len] == '=') {
            size_t val_len = seg - name_len - 1;
            if (val_len >= buf_len) val_len = buf_len - 1;
            memcpy(buf, p + name_len + 1, val_len);
            buf[val_len] = '\0';
            return buf;
        }
        if (!amp) break;
        p = amp + 1;
    }
    return NULL;
}

static int is_hex32(const char *s)
{
    if (strlen(s) != 32) return 0;
    for (int i = 0; i < 32; i++) {
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return 0;
    }
    return 1;
}

static void compute_md5_hex(const char *pw, const char *salt, char *out)
{
    mbedtls_md5_context ctx;
    unsigned char digest[16];
    mbedtls_md5_init(&ctx);
    mbedtls_md5_starts(&ctx);
    mbedtls_md5_update(&ctx, (const unsigned char *)pw, strlen(pw));
    mbedtls_md5_update(&ctx, (const unsigned char *)salt, strlen(salt));
    mbedtls_md5_finish(&ctx, digest);
    mbedtls_md5_free(&ctx);
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        out[i * 2] = hex[digest[i] >> 4];
        out[i * 2 + 1] = hex[digest[i] & 0xf];
    }
    out[32] = '\0';
}

void test_url(void)
{
    printf("[test_url]\n");

    /* URL 编码 */
    char *e = subsonic_url_encode("a b&c=d");
    CHECK_STR_EQ(e, "a%20b%26c%3Dd");
    subsonic_free(e);

    e = subsonic_url_encode("plain-text_1.2~3");
    CHECK_STR_EQ(e, "plain-text_1.2~3");
    subsonic_free(e);

    e = subsonic_url_encode("协议流");
    CHECK_STR_EQ(e, "%E5%8D%8F%E8%AE%AE%E6%B5%81");
    subsonic_free(e);

    /* 业务参数拼接 */
    const char *names[] = { "id", "format", "maxBitRate" };
    const char *values[] = { "abc 123", "mp3", "320" };
    char *q = subsonic_build_extra_query(names, values, 3);
    CHECK_STR_EQ(q, "id=abc%20123&format=mp3&maxBitRate=320");
    subsonic_free(q);

    /* token 认证 URL */
    struct subsonic_client c;
    make_client(&c, 0);
    char *url = NULL;
    CHECK(subsonic_build_get_url(&c, "ping", NULL, &url) == ESP_OK);
    const char *query = strchr(url, '?') + 1;
    char buf[128];
    CHECK_STR_EQ(get_param(query, "u", buf, sizeof(buf)), "demo");
    CHECK_STR_EQ(get_param(query, "v", buf, sizeof(buf)), "1.16.1");
    CHECK_STR_EQ(get_param(query, "c", buf, sizeof(buf)), "esp_test");
    CHECK_STR_EQ(get_param(query, "f", buf, sizeof(buf)), "json");
    char sbuf[64], tbuf[64];
    const char *s = get_param(query, "s", sbuf, sizeof(sbuf));
    const char *t = get_param(query, "t", tbuf, sizeof(tbuf));
    CHECK(s != NULL && strlen(s) == SUBSONIC_SALT_LEN);
    CHECK(t != NULL && is_hex32(t));
    if (s && t) {
        char expect[33];
        compute_md5_hex(c.password, s, expect);
        CHECK_STR_EQ(t, expect);   /* URL 中的 token 必须 = md5(password+salt) */
    }
    /* URL 以 /rest/<endpoint>.view? 开头 */
    CHECK(strncmp(url, "http://192.168.1.10:4533/rest/ping.view?", 40) == 0);
    subsonic_free(url);

    /* extra_query 追加 */
    CHECK(subsonic_build_get_url(&c, "getAlbum", "id=song%201", &url) == ESP_OK);
    CHECK(strstr(url, "id=song%201") != NULL);
    CHECK(strstr(url, "&f=json&id=song%201") != NULL);
    subsonic_free(url);

    /* apiKey 认证：无 u/t/s */
    struct subsonic_client ck;
    make_client(&ck, 1);
    CHECK(subsonic_build_get_url(&ck, "ping", NULL, &url) == ESP_OK);
    query = strchr(url, '?') + 1;
    CHECK_STR_EQ(get_param(query, "apiKey", buf, sizeof(buf)), "key-123");
    CHECK(get_param(query, "u", buf, sizeof(buf)) == NULL);
    CHECK(get_param(query, "t", buf, sizeof(buf)) == NULL);
    CHECK(get_param(query, "s", buf, sizeof(buf)) == NULL);
    subsonic_free(url);

    /* 无效参数 */
    struct subsonic_client bad;
    memset(&bad, 0, sizeof(bad));
    bad.password = NULL;
    CHECK(subsonic_build_get_url(&bad, "ping", NULL, &url) == ESP_ERR_INVALID_ARG);
}