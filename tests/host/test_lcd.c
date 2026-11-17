#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "lcd.h"

static void test_rect_validity_uses_visible_panel_bounds(void)
{
    assert(Lcd_RangeIsValid(0U, 0U, 239U, 279U));
    assert(!Lcd_RangeIsValid(0U, 0U, 240U, 279U));
    assert(!Lcd_RangeIsValid(0U, 0U, 239U, 280U));
    assert(!Lcd_RangeIsValid(5U, 5U, 4U, 10U));
}

static void test_rgb565_packs_for_spi_high_byte_first(void)
{
    uint8_t bytes[2];

    assert(COLOR(255U, 0U, 0U) == 0xF800U);
    assert(COLOR(0U, 255U, 0U) == 0x07E0U);
    assert(COLOR(0U, 0U, 255U) == 0x001FU);
    assert(Lcd_Color2RGB565(255U, 0U, 0U) == COLOR(255U, 0U, 0U));
    assert(Lcd_Color2RGB565(0U, 255U, 0U) == COLOR(0U, 255U, 0U));
    assert(Lcd_Color2RGB565(0U, 0U, 255U) == COLOR(0U, 0U, 255U));
    assert(COLOR_RED == 0xF800U);
    assert(COLOR_GREEN == 0x07E0U);
    assert(COLOR_BLUE == 0x001FU);
    assert(COLOR_WHITE == 0xFFFFU);

    Lcd_ColorPackSpi(0xF800U, bytes);
    assert(bytes[0] == 0xF8U);
    assert(bytes[1] == 0x00U);
}

static void test_out_of_bounds_rect_is_rejected(void)
{
    LcdWindow_t window;

    assert(!Lcd_SetWindow(0U, 0U, 240U, 279U, &window));
    assert(!Lcd_SetWindow(0U, 0U, 239U, 280U, &window));
    assert(!Lcd_SetWindow(10U, 10U, 9U, 20U, &window));
}

static void test_full_screen_window_applies_y_offset(void)
{
    LcdWindow_t window;

    assert(Lcd_SetWindow(0U, 0U, 239U, 279U, &window));
    assert(window.x1 == 0U);
    assert(window.x2 == 239U);
    assert(window.y1 == 20U);
    assert(window.y2 == 299U);
}

int main(void)
{
    test_rect_validity_uses_visible_panel_bounds();
    test_rgb565_packs_for_spi_high_byte_first();
    test_out_of_bounds_rect_is_rejected();
    test_full_screen_window_applies_y_offset();
    puts("lcd tests passed");
    return 0;
}
