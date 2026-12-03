#include "ui_time_math.h"

#include <stdio.h>

static int s_failures;

#define TEST_ASSERT(condition)                                                     \
    do                                                                             \
    {                                                                              \
        if (!(condition))                                                          \
        {                                                                          \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);            \
            s_failures++;                                                          \
        }                                                                          \
    } while (0)

static void test_24_to_12_hour(void)
{
    TEST_ASSERT(UiTime_To12Hour(0U) == 12U);
    TEST_ASSERT(UiTime_To12Hour(1U) == 1U);
    TEST_ASSERT(UiTime_To12Hour(11U) == 11U);
    TEST_ASSERT(UiTime_To12Hour(12U) == 12U);
    TEST_ASSERT(UiTime_To12Hour(13U) == 1U);
    TEST_ASSERT(UiTime_To12Hour(23U) == 11U);
}

static void test_roller_index_mapping(void)
{
    TEST_ASSERT(UiTime_Hour24ToRollerIndex(0U) == 0U);
    TEST_ASSERT(UiTime_Hour24ToRollerIndex(1U) == 1U);
    TEST_ASSERT(UiTime_Hour24ToRollerIndex(12U) == 0U);
    TEST_ASSERT(UiTime_Hour24ToRollerIndex(23U) == 11U);

    TEST_ASSERT(UiTime_RollerIndexToHour12(0U) == 12U);
    TEST_ASSERT(UiTime_RollerIndexToHour12(1U) == 1U);
    TEST_ASSERT(UiTime_RollerIndexToHour12(11U) == 11U);
}

static void test_12_to_24_hour(void)
{
    TEST_ASSERT(UiTime_To24Hour(12U, false) == 0U);
    TEST_ASSERT(UiTime_To24Hour(1U, false) == 1U);
    TEST_ASSERT(UiTime_To24Hour(11U, false) == 11U);
    TEST_ASSERT(UiTime_To24Hour(12U, true) == 12U);
    TEST_ASSERT(UiTime_To24Hour(1U, true) == 13U);
    TEST_ASSERT(UiTime_To24Hour(11U, true) == 23U);
}

static void test_time_validation(void)
{
    TEST_ASSERT(UiTime_IsValid24(0U, 0U, 0U));
    TEST_ASSERT(UiTime_IsValid24(23U, 59U, 59U));
    TEST_ASSERT(!UiTime_IsValid24(24U, 0U, 0U));
    TEST_ASSERT(!UiTime_IsValid24(0U, 60U, 0U));
    TEST_ASSERT(!UiTime_IsValid24(0U, 0U, 60U));
}

int main(void)
{
    test_24_to_12_hour();
    test_roller_index_mapping();
    test_12_to_24_hour();
    test_time_validation();

    if (s_failures != 0)
    {
        printf("%d assertion(s) failed\n", s_failures);
        return 1;
    }

    printf("all time math tests passed\n");
    return 0;
}