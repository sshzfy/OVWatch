#include "ui_info_view.h"

#include "app_info.h"

#include "lvgl/lvgl.h"
#include "ui.h"

#include <stdint.h>

#define UI_INFO_OK_COLOR 0x00C800U    // 正常状态颜色（绿色）
#define UI_INFO_ERROR_COLOR 0xFF4040U // 故障状态颜色（红色）

static uint32_t s_last_code = UINT32_MAX; // 上次显示的错误码

#if APP_DEBUG_TASK_STACK_USAGE
static AppTaskStats_t s_last_stats =
    {
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
};
#endif

/* ================ 缓存与文本转换 ================ */

/** @brief 进入页面时重置“上次显示值”缓存 */
static void UiInfoView_ResetCache(void)
{
    s_last_code = UINT32_MAX;

#if APP_DEBUG_TASK_STACK_USAGE
    s_last_stats.percent_total = APP_TASK_STATS_PERCENT_INVALID;
    s_last_stats.percent_display = APP_TASK_STATS_PERCENT_INVALID;
    s_last_stats.percent_input = APP_TASK_STATS_PERCENT_INVALID;
    s_last_stats.percent_sensor = APP_TASK_STATS_PERCENT_INVALID;
    s_last_stats.percent_motion = APP_TASK_STATS_PERCENT_INVALID;
    s_last_stats.percent_datasave = APP_TASK_STATS_PERCENT_INVALID;
#endif
}

#if APP_DEBUG_TASK_STACK_USAGE
/** @brief 把百分比转成 "xx%" 或 "--" 文本
 *  @param percent 百分比
 *  @param out 输出缓冲区，必须有 5 个字符空间
 */
static void UiInfoView_PercentToText(uint8_t percent, char *out)
{
    if (percent == APP_TASK_STATS_PERCENT_INVALID)
    {
        out[0] = '-';
        out[1] = '-';
        out[2] = '\0';
    }
    else if (percent >= 100U)
    {
        out[0] = '1';
        out[1] = '0';
        out[2] = '0';
        out[3] = '%';
        out[4] = '\0';
    }
    else if (percent >= 10U)
    {
        out[0] = (char)('0' + (percent / 10U));
        out[1] = (char)('0' + (percent % 10U));
        out[2] = '%';
        out[3] = '\0';
    }
    else
    {
        out[0] = (char)('0' + percent);
        out[1] = '%';
        out[2] = '\0';
    }
}
#endif

/* ================ 页面加载与刷新 ================ */

/** @brief 进入 Info 页时强制重置缓存并刷新一次 */
void UiInfoView_Load(void)
{
    UiInfoView_ResetCache();
    UiInfoView_Update();
}

/** @brief 刷新 Info 页的系统状态行和栈占用百分比 */
void UiInfoView_Update(void)
{
    uint32_t code;

#if APP_DEBUG_TASK_STACK_USAGE
    AppTaskStats_t stats;
    char total_text[5];
    char display_text[5];
    char input_text[5];
    char sensor_text[5];
    char motion_text[5];
    char datasave_text[5];
    bool stack_changed;
#endif

    if (ui_Info == NULL)
    {
        return;
    }

    code = AppStatus_Get();
    if (code != s_last_code)
    {
        if (code == 0U)
        {
            lv_obj_set_style_text_color(ui_StatusLabel, lv_color_hex(UI_INFO_OK_COLOR), 0U);
            lv_label_set_text(ui_StatusLabel, "系统状态:正常");
        }
        else
        {
            lv_obj_set_style_text_color(ui_StatusLabel, lv_color_hex(UI_INFO_ERROR_COLOR), 0U);
            lv_label_set_text_fmt(ui_StatusLabel, "系统状态:故障 E%lu", (unsigned long)code);
        }
        s_last_code = code;
    }

#if APP_DEBUG_TASK_STACK_USAGE
    AppTaskStats_GetStackUsage(&stats);
    stack_changed = (stats.percent_total != s_last_stats.percent_total) ||
                    (stats.percent_display != s_last_stats.percent_display) ||
                    (stats.percent_input != s_last_stats.percent_input) ||
                    (stats.percent_sensor != s_last_stats.percent_sensor) ||
                    (stats.percent_motion != s_last_stats.percent_motion) ||
                    (stats.percent_datasave != s_last_stats.percent_datasave);

    if (stack_changed == true)
    {
        UiInfoView_PercentToText(stats.percent_total, total_text);
        UiInfoView_PercentToText(stats.percent_display, display_text);
        UiInfoView_PercentToText(stats.percent_input, input_text);
        UiInfoView_PercentToText(stats.percent_sensor, sensor_text);
        UiInfoView_PercentToText(stats.percent_motion, motion_text);
        UiInfoView_PercentToText(stats.percent_datasave, datasave_text);

        lv_label_set_text_fmt(ui_SystemLabel,
                              "total usage:%s\nDisplay:%s\nInput:%s\nSensor:%s\nMotion:%s\nDatasave:%s",
                              total_text, display_text, input_text, sensor_text,
                              motion_text, datasave_text);
        s_last_stats = stats;
    }

#else
    /* 调试功能关闭：隐藏生成文件里的栈占用占位标签，避免显示静态占位文本 */
    lv_obj_add_flag(ui_SystemLabel, LV_OBJ_FLAG_HIDDEN);
#endif
}
