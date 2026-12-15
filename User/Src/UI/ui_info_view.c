#include "ui_view.h"

#include "app_status.h"
#include "app_task_stats.h"

#include "lvgl/lvgl.h"
#include "ui.h"

#include <stdint.h>

#define UI_INFO_OK_COLOR 0x00C800U    // 正常状态颜色（绿色）
#define UI_INFO_ERROR_COLOR 0xFF4040U // 故障状态颜色（红色）

static lv_obj_t *s_info_screen = NULL;    // 当前缓存对应的 Info 屏幕对象
static uint32_t s_last_code = UINT32_MAX; // 上次显示的错误码
static AppTaskStats_t s_last_stats =
    {
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
};

/* ================ Phase 0 临时测量：LVGL 堆基线（测完删除） ================ */
#define UI_INFO_MEM_SAMPLE_PERIOD_MS 500U // 采样周期，避免频繁重设标签文本造成额外内存抖动

static lv_mem_monitor_t s_mem_boot;        // 只有 Home 页面时的基线快照
static bool s_mem_boot_valid = false;      // 基线快照是否已采集
static lv_mem_monitor_t s_mem_live;        // 最近一次采样的实时堆状态
static uint32_t s_mem_last_sample_ms = 0U; // 上次采样时间
static bool s_mem_live_valid = false;      // 是否已有实时采样

/** @brief Phase 0 临时接口：采集只有 Home 页面时的 LVGL 堆基线
 *  @note 由 TaskInit 在首帧刷新后调用一次；LVGL 堆基线测完删除。
 */
void UiInfoView_CaptureBootMem(void)
{
    if (s_mem_boot_valid == true)
    {
        return;
    }

    lv_mem_monitor(&s_mem_boot);
    s_mem_boot_valid = true;
}

/** @brief 页面回收后重置缓存，保证新页面的占位文本会被刷新 */
static void UiInfoView_ResetCache(void)
{
    if (s_info_screen == ui_Info)
    {
        return;
    }

    s_info_screen = ui_Info;
    s_last_code = UINT32_MAX;
    s_last_stats.total = APP_TASK_STATS_PERCENT_INVALID;
    s_last_stats.display = APP_TASK_STATS_PERCENT_INVALID;
    s_last_stats.input = APP_TASK_STATS_PERCENT_INVALID;
    s_last_stats.sensor = APP_TASK_STATS_PERCENT_INVALID;
    s_last_stats.motion = APP_TASK_STATS_PERCENT_INVALID;
    s_last_stats.datasave = APP_TASK_STATS_PERCENT_INVALID;
}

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

/** @brief 进入 Info 页时强制重置缓存并刷新一次 */
void UiInfoView_Load(void)
{
    /* 置空屏幕缓存，确保 UiInfoView_ResetCache() 一定走重置分支（重建后指针可能复用） */
    s_info_screen = NULL;
    UiInfoView_Update();
}

/** @brief 刷新 Info 页的系统状态行、栈占用百分比和 LVGL 堆占用（Phase 0 临时） */
void UiInfoView_Update(void)
{
    uint32_t code;
    AppTaskStats_t stats;
    char total_text[5];
    char display_text[5];
    char input_text[5];
    char sensor_text[5];
    char motion_text[5];
    char datasave_text[5];
    uint32_t now_ms;
    bool stack_changed;
    bool mem_due = false;

    if ((ui_Info == NULL) || (ui_StatusLabel == NULL) || (ui_SystemLabel == NULL))
    {
        s_info_screen = NULL;
        return;
    }

    UiInfoView_ResetCache();

    if (lv_scr_act() != ui_Info)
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

    AppTaskStats_GetStackUsage(&stats);
    stack_changed = (stats.total != s_last_stats.total) ||
                    (stats.display != s_last_stats.display) ||
                    (stats.input != s_last_stats.input) ||
                    (stats.sensor != s_last_stats.sensor) ||
                    (stats.motion != s_last_stats.motion) ||
                    (stats.datasave != s_last_stats.datasave);

    /* Phase 0：限频采样 LVGL 堆，free/peak/used/frag 直接来自 lv_mem_monitor */
    now_ms = lv_tick_get();
    if ((s_mem_live_valid == false) ||
        ((uint32_t)(now_ms - s_mem_last_sample_ms) >= UI_INFO_MEM_SAMPLE_PERIOD_MS))
    {
        lv_mem_monitor(&s_mem_live);
        s_mem_last_sample_ms = now_ms;
        s_mem_live_valid = true;
        mem_due = true;
    }

    if ((stack_changed == true) || (mem_due == true))
    {
        UiInfoView_PercentToText(stats.total, total_text);
        UiInfoView_PercentToText(stats.display, display_text);
        UiInfoView_PercentToText(stats.input, input_text);
        UiInfoView_PercentToText(stats.sensor, sensor_text);
        UiInfoView_PercentToText(stats.motion, motion_text);
        UiInfoView_PercentToText(stats.datasave, datasave_text);

        lv_label_set_text_fmt(ui_SystemLabel,
                              "total usage:%s\nDisplay:%s\nInput:%s\nSensor:%s\nMotion:%s\nDatasave:%s\n"
                              "LVGL free:%luB\nLVGL peak:%luB\nused:%u%%\nfrag:%u%%\nboot free:%luB\npeak:%luB",
                              total_text, display_text, input_text, sensor_text,
                              motion_text, datasave_text,
                              (unsigned long)s_mem_live.free_size, (unsigned long)s_mem_live.max_used,
                              (unsigned)s_mem_live.used_pct, (unsigned)s_mem_live.frag_pct,
                              (unsigned long)s_mem_boot.free_size, (unsigned long)s_mem_boot.max_used);
        s_last_stats = stats;
    }
}
