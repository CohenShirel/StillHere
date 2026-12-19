/* Proves the test pipeline works (Unity + make test + CI).
 * Delete this file once the first real test (test_detect.c) exists. */
#include "unity.h"

void setUp(void)
{
}
void tearDown(void)
{
}

static void test_unity_runs(void)
{
    TEST_ASSERT_EQUAL_INT(4, 2 + 2);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_unity_runs);
    return UNITY_END();
}
