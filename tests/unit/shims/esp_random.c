/* 宿主测试用 esp_random 实现：确定性 xorshift32（便于复现） */
#include "esp_random.h"

static uint32_t s_state = 0x12345678u;

uint32_t esp_random(void)
{
    s_state ^= s_state << 13;
    s_state ^= s_state >> 17;
    s_state ^= s_state << 5;
    return s_state;
}