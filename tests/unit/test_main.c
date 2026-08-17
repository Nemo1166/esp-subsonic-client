#include "test.h"

int g_failures = 0;
int g_passes = 0;

int main(void)
{
    printf("== subsonic_client unit tests ==\n");
    test_auth();
    test_url();
    test_json();
    test_error();
    printf("== result: %d passed, %d failed ==\n", g_passes, g_failures);
    return g_failures == 0 ? 0 : 1;
}