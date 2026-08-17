/* 极简宿主测试框架 */
#pragma once

#include <stdio.h>
#include <string.h>

extern int g_failures;
extern int g_passes;

#define CHECK(cond) \
    do { \
        if (cond) { \
            g_passes++; \
        } else { \
            g_failures++; \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        } \
    } while (0)

#define CHECK_STR_EQ(a, b) \
    do { \
        const char *va = (a); \
        const char *vb = (b); \
        if (va != NULL && vb != NULL && strcmp(va, vb) == 0) { \
            g_passes++; \
        } else { \
            g_failures++; \
            printf("  FAIL %s:%d: strcmp(\"%s\", \"%s\")\n", __FILE__, __LINE__, \
                   va ? va : "(null)", vb ? vb : "(null)"); \
        } \
    } while (0)

/* 各测试模块 */
void test_auth(void);
void test_url(void);
void test_json(void);
void test_error(void);