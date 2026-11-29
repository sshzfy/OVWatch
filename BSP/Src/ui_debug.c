#include "ui_debug.h"

#include "lvgl/lvgl.h"
#include "screens/ui_Home.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stdbool.h>
#include <stdint.h>

LV_FONT_DECLARE(ui_font_Cn12);

#define UI_DEBUG_DOT_X 20             // 诊断红点 X 坐标
#define UI_DEBUG_DOT_Y 5              // 诊断红点 Y 坐标
#define UI_DEBUG_DOT_SIZE 8           // 诊断红点大小
#define UI_DEBUG_LABEL_X 40           // 错误码标签 X 坐标
#define UI_DEBUG_LABEL_Y 2            // 错误码标签 Y 坐标
#define UI_DEBUG_DOT_COLOR 0xFF0000U  // 诊断红点颜色为红色
#define UI_DEBUG_TEXT_COLOR 0xFF4040U // 错误码标签颜色为红色

static volatile uint32_t s_pending_code = 0U;     // 待处理错误码
static volatile bool s_has_pending = false;       // 是否有待处理错误码
static volatile bool s_has_clear_request = false; // 是否有清除错误码请求

static lv_obj_t *s_debug_home = NULL;
static lv_obj_t *s_debug_dot = NULL;
static lv_obj_t *s_debug_label = NULL;

/** @brief 在 Home 页面创建诊断红点和错误码标签；对象只创建一次。 */
static bool UiDebug_EnsureObjects(void)
{
    if (ui_Home == NULL)
    {
        return false;
    }

    if ((s_debug_home == ui_Home) && (s_debug_dot != NULL) && (s_debug_label != NULL))
    {
        return true;
    }

    s_debug_dot = lv_obj_create(ui_Home);
    lv_obj_set_size(s_debug_dot, UI_DEBUG_DOT_SIZE, UI_DEBUG_DOT_SIZE);
    lv_obj_set_x(s_debug_dot, UI_DEBUG_DOT_X);
    lv_obj_set_y(s_debug_dot, UI_DEBUG_DOT_Y);
    lv_obj_set_style_bg_color(s_debug_dot, lv_color_hex(UI_DEBUG_DOT_COLOR), 0U);
    lv_obj_set_style_bg_opa(s_debug_dot, LV_OPA_COVER, 0U);
    lv_obj_set_style_radius(s_debug_dot, LV_RADIUS_CIRCLE, 0U);
    lv_obj_set_style_border_width(s_debug_dot, 0, 0U);
    lv_obj_clear_flag(s_debug_dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_debug_dot, LV_OBJ_FLAG_HIDDEN);

    s_debug_label = lv_label_create(ui_Home);
    lv_obj_set_x(s_debug_label, UI_DEBUG_LABEL_X);
    lv_obj_set_y(s_debug_label, UI_DEBUG_LABEL_Y);
    lv_obj_set_width(s_debug_label, LV_SIZE_CONTENT);
    lv_obj_set_style_text_color(s_debug_label, lv_color_hex(UI_DEBUG_TEXT_COLOR), 0U);
    lv_obj_set_style_text_font(s_debug_label, &ui_font_Cn12, 0U);
    lv_obj_set_style_text_align(s_debug_label, LV_TEXT_ALIGN_LEFT, 0U);
    lv_obj_add_flag(s_debug_label, LV_OBJ_FLAG_HIDDEN);

    lv_obj_move_foreground(s_debug_dot);
    lv_obj_move_foreground(s_debug_label);
    s_debug_home = ui_Home;

    return true;
}

/** @brief 上报错误码，显示在 Home 页面诊断红点和错误码标签上。 */
void UiDebug_ReportError(uint32_t code)
{
    if (code == 0U)
    {
        UiDebug_ClearError();
        return;
    }

    taskENTER_CRITICAL();
    s_pending_code = code;
    s_has_pending = true;
    s_has_clear_request = false;
    taskEXIT_CRITICAL();
}

/** @brief 清除错误码，隐藏 Home 页面诊断红点和错误码标签。 */
void UiDebug_ClearError(void)
{
    taskENTER_CRITICAL();
    s_has_pending = false;
    s_has_clear_request = true;
    taskEXIT_CRITICAL();
}

/** @brief 处理错误码显示。 */
void UiDebug_Process(void)
{
    uint32_t code = 0U;
    bool show_error;
    bool clear_error;

    if (ui_Home == NULL)
    {
        return;
    }

    taskENTER_CRITICAL();
    show_error = s_has_pending;
    clear_error = s_has_clear_request;
    code = s_pending_code;
    s_has_pending = false;
    s_has_clear_request = false;
    taskEXIT_CRITICAL();

    if (show_error == true)
    {
        if (UiDebug_EnsureObjects() == true)
        {
            lv_label_set_text_fmt(s_debug_label, "E%lu", (unsigned long)code);
            lv_obj_clear_flag(s_debug_dot, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(s_debug_label, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(s_debug_dot);
            lv_obj_move_foreground(s_debug_label);
        }
    }
    else if ((clear_error == true) && (s_debug_home == ui_Home))
    {
        if (s_debug_dot != NULL)
        {
            lv_obj_add_flag(s_debug_dot, LV_OBJ_FLAG_HIDDEN);
        }
        if (s_debug_label != NULL)
        {
            lv_obj_add_flag(s_debug_label, LV_OBJ_FLAG_HIDDEN);
        }
    }
}
