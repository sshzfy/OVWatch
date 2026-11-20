#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "lcd.h"

static void test_rgb565_macro(void)
{
    assert(COLOR(255U, 0U, 0U) == 0xF800U);
    assert(COLOR(0U, 255U, 0U) == 0x07E0U);
    assert(COLOR(0U, 0U, 255U) == 0x001FU);
    assert(COLOR(255U, 255U, 255U) == 0xFFFFU);
    assert(COLOR(0U, 0U, 0U) == 0x0000U);
    assert(COLOR_RED == 0xF800U);
    assert(COLOR_GREEN == 0x07E0U);
    assert(COLOR_BLUE == 0x001FU);
    assert(COLOR_WHITE == 0xFFFFU);
}

int main(void)
{
    test_rgb565_macro();
    puts("lcd tests passed");
    return 0;
}