/* 错误映射单元测试：subsonic-response 状态 / 错误码 / 消息截断 */
#include "test.h"
#include "subsonic_priv.h"

#include <string.h>

void test_error(void)
{
    printf("[test_error]\n");

    struct subsonic_client c;
    memset(&c, 0, sizeof(c));

    /* 成功响应 */
    cJSON *root = NULL;
    CHECK(subsonic_parse_response(&c,
        "{\"subsonic-response\":{\"status\":\"ok\",\"version\":\"1.16.1\"}}",
        &root) == ESP_OK);
    CHECK(root != NULL);
    CHECK(c.has_last_error == false);
    cJSON_Delete(root);

    /* 失败：code 40 */
    root = NULL;
    CHECK(subsonic_parse_response(&c,
        "{\"subsonic-response\":{\"status\":\"failed\",\"error\":{\"code\":40,\"message\":\"Wrong username or password\"}}}",
        &root) == ESP_FAIL);
    CHECK(root == NULL);
    CHECK(c.has_last_error == true);
    CHECK(c.last_error.code == 40);
    CHECK_STR_EQ(c.last_error.message, "Wrong username or password");

    /* 失败：code 70（数据不存在） */
    CHECK(subsonic_parse_response(&c,
        "{\"subsonic-response\":{\"status\":\"failed\",\"error\":{\"code\":70,\"message\":\"Not found\"}}}",
        &root) == ESP_FAIL);
    CHECK(c.last_error.code == 70);
    CHECK_STR_EQ(c.last_error.message, "Not found");

    /* 失败：无 error 对象 -> code 0 / 空消息 */
    CHECK(subsonic_parse_response(&c,
        "{\"subsonic-response\":{\"status\":\"failed\"}}",
        &root) == ESP_FAIL);
    CHECK(c.last_error.code == 0);
    CHECK(c.last_error.message[0] == '\0');

    /* 未知 status */
    CHECK(subsonic_parse_response(&c,
        "{\"subsonic-response\":{\"status\":\"weird\"}}",
        &root) == ESP_FAIL);

    /* 缺少 status */
    CHECK(subsonic_parse_response(&c,
        "{\"subsonic-response\":{\"version\":\"1.16.1\"}}",
        &root) == ESP_FAIL);

    /* 缺少 subsonic-response */
    CHECK(subsonic_parse_response(&c, "{\"foo\":1}", &root) == ESP_FAIL);

    /* 非法 JSON */
    CHECK(subsonic_parse_response(&c, "not json {", &root) == ESP_FAIL);
    CHECK(root == NULL);

    /* 消息超长截断（buffer 128 字节） */
    char big[300];
    memset(big, 'x', sizeof(big) - 1);
    big[sizeof(big) - 1] = '\0';
    char json[512];
    snprintf(json, sizeof(json),
             "{\"subsonic-response\":{\"status\":\"failed\",\"error\":{\"code\":0,\"message\":\"%s\"}}}",
             big);
    CHECK(subsonic_parse_response(&c, json, &root) == ESP_FAIL);
    CHECK(strlen(c.last_error.message) == sizeof(c.last_error.message) - 1);
    CHECK(strlen(c.last_error.message) > 100);

    /* 每次解析前 has_last_error 由 subsonic_request 重置；此处验证成功解析不置位 */
    c.has_last_error = true;
    CHECK(subsonic_parse_response(&c,
        "{\"subsonic-response\":{\"status\":\"ok\"}}", &root) == ESP_OK);
    /* 成功路径不清除旧错误状态（由调用方在请求入口重置） */
    CHECK(c.has_last_error == true);
    cJSON_Delete(root);
}