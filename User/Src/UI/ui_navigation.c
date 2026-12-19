#include "ui_navigation.h"

#include "ui.h"
#include "ui_home_view.h"
#include "ui_clock_view.h"
#include "ui_sensor_view.h"
#include "ui_config_view.h"
#include "ui_info_view.h"
#include "ui_touchcal_view.h"

#include "lvgl/lvgl.h"

#include <string.h>

#define UI_NAVIGATION_HISTORY_DEPTH 6U  // 最多保存 6 层返回路径
#define UI_NAVIGATION_ANIM_MS 200U      // 页面切换动画时间，单位毫秒
#define UI_NAV_LEAVING_GRACE_MS 300U    // 离开后的宽限时间，需大于切页动画时间
#define UI_NAV_DESTROY_DELAY_MS 1000U   // READY 页面进入可销毁状态前的最短保留时间
#define UI_NAV_TRANSITION_GUARD_MS 250U // 切页后忽略新导航请求的保护时间
#define UI_NAV_CACHE_PAGES 1U           // 当前页之外保留的非常驻缓存页数（加常驻 Home 最多 3 页）

/* ================ 页面标志位 ================ */

typedef enum
{
    UI_NAV_PAGE_FLAG_PINNED = 0x01U, // 常驻页面，不参与缓存淘汰
} UiNavigation_PageFlag_t;

/* ================ 每个页面需要保存屏幕对象、创建/销毁函数、生命周期回调和调试名称 ================ */

typedef struct
{
    lv_obj_t **screen;             // 页面屏幕对象指针,使用二级指针存储屏幕对象,避免编译期取到的 NULL（ui_Home_screen_init 未运行时）无法修改
    void (*init)(void);            // 页面初始化函数指针
    void (*destroy)(void);         // 页面销毁函数指针
    void (*on_enter)(void);        // 进入页面：回填数据、启动页面操作
    void (*on_exit)(void);         // 离开页面：停止页面操作
    void (*on_tick)(void);         // 当前页每轮刷新
    const char *name;              // 页面名称
    UiNavigation_PageFlag_t flags; // UI_NAV_PAGE_FLAG_*
} UiNavigation_PageDef_t;

/* ================ 页面运行时状态 ================ */

typedef struct
{
    UiPageState_t state;     // 页面生命周期状态
    uint32_t last_active_ms; // 最近一次进入时间
    uint32_t leave_ms;       // 最近一次离开时间
} UiPageRuntime_t;

/* 页面定义数组 */
/* 页面 hook 说明：
 * - on_enter：页面加载后回填数据、启动页面操作；
 * - on_exit：离开页面时停止页面操作（LVGL 对象延迟销毁）；
 * - on_tick：处于 ACTIVE 状态的页面每轮调用；非活动缓存页不刷新；
 * - Timer / Heartrate / Compass 业务尚未接入，对应 hook 留空作为预留位置：
 *     Timer     -> UiTimerView_Load / UiTimerView_Tick
 *     Heartrate -> UiHeartrateView_Start / UiHeartrateView_Stop / UiHeartrateView_Tick
 *     Compass   -> UiCompassView_Start / UiCompassView_Stop / UiCompassView_Tick
 *   接入时再实现并绑定，不要在页面回调里直接创建/删除共享任务。
 */
static const UiNavigation_PageDef_t s_pages[UI_PAGE_COUNT] =
    {
        {&ui_Home,        ui_Home_screen_init,        ui_Home_screen_destroy,        UiHomeView_Load,                     NULL,                UiHomeView_Tick,   "Home",        UI_NAV_PAGE_FLAG_PINNED},
        {&ui_Setting,     ui_Setting_screen_init,     ui_Setting_screen_destroy,     NULL,                                NULL,                NULL,              "Setting",     0U},
        {&ui_ClockDate,   ui_ClockDate_screen_init,   ui_ClockDate_screen_destroy,   UiClockDateView_LoadClockDateEditor, NULL,                NULL,              "ClockDate",   0U},
        {&ui_Calendar,    ui_Calendar_screen_init,    ui_Calendar_screen_destroy,    NULL,                                NULL,                NULL,              "Calendar",    0U},
        {&ui_Timer,       ui_Timer_screen_init,       ui_Timer_screen_destroy,       NULL,                                NULL,                NULL,              "Timer",       0U},
        {&ui_Environment, ui_Environment_screen_init, ui_Environment_screen_destroy, UiSensorView_LoadEnvironmentPage,    NULL,                UiSensorView_Tick, "Environment", 0U},
        {&ui_Heartrate,   ui_Heartrate_screen_init,   ui_Heartrate_screen_destroy,   NULL,                                NULL,                NULL,              "Heartrate",   0U},
        {&ui_Compass,     ui_Compass_screen_init,     ui_Compass_screen_destroy,     NULL,                                NULL,                NULL,              "Compass",     0U},
        {&ui_Config,      ui_Config_screen_init,      ui_Config_screen_destroy,      UiConfigView_Load,                   UiConfigView_OnExit, NULL,              "Config",      0U},
        {&ui_Info,        ui_Info_screen_init,        ui_Info_screen_destroy,        UiInfoView_Load,                     NULL,                UiInfoView_Tick,   "Info",        0U},
        {&ui_TouchCal,    ui_TouchCal_screen_init,    ui_TouchCal_screen_destroy,    UiTouchCalView_Load,                 NULL,                NULL,              "TouchCal",    0U}
};

static UiPageRuntime_t s_page_runtime[UI_PAGE_COUNT]; // 运行时状态数组

static UiPage_t s_current_page = UI_PAGE_HOME;          // 当前显示的页面
static UiPage_t s_history[UI_NAVIGATION_HISTORY_DEPTH]; // 返回路径栈
static uint8_t s_history_depth = 0U;                    // 当前栈深度
static uint32_t s_last_transition_ms = 0U;              // 最近一次切页时间，用于过渡保护

static void UiNavigation_GoToHome(void);

/* ================ 导航方向 ================ */

typedef enum
{
    UI_NAV_FORWARD = 0,
    UI_NAV_BACK
} UiNavigation_Direction_t;

/* ================ 导航内部工具 ================ */

/** @brief 根据来源页、目标页和导航方向选择切页动画
 *  @param from_page 来源页索引
 *  @param to_page 目标页索引
 *  @param direction 导航方向
 *  @return 切页动画类型
 */
static lv_scr_load_anim_t UiNavigation_GetAnimation(UiPage_t from_page, UiPage_t to_page, UiNavigation_Direction_t direction)
{
    if ((from_page == UI_PAGE_SETTING) && (to_page == UI_PAGE_HOME))
    {
        return LV_SCR_LOAD_ANIM_OVER_BOTTOM; /* 从上往下切 */
    }

    if (direction == UI_NAV_BACK)
    {
        if ((from_page != UI_PAGE_HOME) && (to_page == UI_PAGE_SETTING))
        {
            return LV_SCR_LOAD_ANIM_OVER_RIGHT; /* 从左往右切 */
        }
    }
    else
    {
        if ((from_page == UI_PAGE_HOME) && (to_page == UI_PAGE_SETTING))
        {
            return LV_SCR_LOAD_ANIM_OVER_TOP; /* 从下往上切 */
        }
        if ((from_page == UI_PAGE_SETTING) && (to_page != UI_PAGE_HOME))
        {
            return LV_SCR_LOAD_ANIM_OVER_LEFT; /* 从右往左切 */
        }
    }

    return LV_SCR_LOAD_ANIM_FADE_ON; /* 默认淡入淡出动画 */
}

/** @brief 是否处于切页过渡保护窗口内 */
static bool UiNavigation_IsTransitionBusy(void)
{
    return (uint32_t)(lv_tick_get() - s_last_transition_ms) < UI_NAV_TRANSITION_GUARD_MS;
}

/** @brief 销毁指定页面的 LVGL 对象并重置运行时状态
 *  @param page 要销毁的页面索引
 */
static void UiNavigation_DestroyPageInternal(UiPage_t page)
{
    const UiNavigation_PageDef_t *page_def = &s_pages[page];

    if (*(page_def->screen) != NULL)
    {
        page_def->destroy();
        *(page_def->screen) = NULL;
    }

    s_page_runtime[page].state = UI_PAGE_STATE_UNINIT;
    s_page_runtime[page].last_active_ms = 0U;
    s_page_runtime[page].leave_ms = 0U;
}

/** @brief 将当前页面压入返回栈；栈满时丢弃最旧记录
 *  @param page 要压入栈的页面索引
 */
static void UiNavigation_PushHistory(UiPage_t page)
{
    if (s_history_depth < UI_NAVIGATION_HISTORY_DEPTH)
    {
        s_history[s_history_depth] = page;
        s_history_depth++;
        return;
    }

    (void)memmove(&s_history[0], &s_history[1], sizeof(s_history[0]) * (UI_NAVIGATION_HISTORY_DEPTH - 1U)); /* 移动栈中所有元素，覆盖最旧记录 */
    s_history[UI_NAVIGATION_HISTORY_DEPTH - 1U] = page;                                                     // 最新页面压入栈顶
}

/* ================ 页面初始化与切换 ================ */

/** @brief 初始化导航状态 */
void UiNavigation_Init(void)
{
    for (uint8_t i = 0U; i < (uint8_t)UI_PAGE_COUNT; i++)
    {
        s_page_runtime[i].state = UI_PAGE_STATE_UNINIT;
        s_page_runtime[i].last_active_ms = 0U;
        s_page_runtime[i].leave_ms = 0U;
    }

    s_current_page = UI_PAGE_HOME;
    s_history_depth = 0U;

    /* ui_init() 已经创建并显示 Home，这里直接把 Home 标记为当前活动页 */
    if (*(s_pages[UI_PAGE_HOME].screen) != NULL)
    {
        s_page_runtime[UI_PAGE_HOME].state = UI_PAGE_STATE_ACTIVE;
        s_page_runtime[UI_PAGE_HOME].last_active_ms = lv_tick_get();
    }

    /* 启动阶段不处于切页过渡期，避免挡住首次导航 */
    s_last_transition_ms = lv_tick_get() - UI_NAV_TRANSITION_GUARD_MS;
}

/** @brief LVGL 当前显示目标页，并执行页面生命周期回调
 *  @param page 要显示的页面索引
 *  @param animation 切页动画类型
 *  @return true 表示目标页已就绪并完成切换；false 表示目标页创建失败，当前页保持不变
 */
static bool UiNavigation_LoadPage(UiPage_t page, lv_scr_load_anim_t animation)
{
    const UiNavigation_PageDef_t *page_def;     // 目标页面定义
    const UiNavigation_PageDef_t *old_page_def; // 旧页面定义
    uint32_t now;

    page_def = &s_pages[page];

    /* 目标页未创建时懒创建；DESTROY_PENDING 的页面 screen 仍有效，会被直接复用并取消销毁 */
    if (*(page_def->screen) == NULL)
    {
        page_def->init();
    }
    if (*(page_def->screen) == NULL)
    {
        return false; /* 页面初始化失败，不切换，当前页保持 ACTIVE */
    }

    now = lv_tick_get();

    /* 旧页先执行 on_exit 停止页面操作，LVGL 对象保留到宽限期后再销毁 */
    old_page_def = &s_pages[s_current_page];
    if (s_page_runtime[s_current_page].state == UI_PAGE_STATE_ACTIVE)
    {
        if (old_page_def->on_exit != NULL)
        {
            old_page_def->on_exit();
        }
        s_page_runtime[s_current_page].state = UI_PAGE_STATE_LEAVING;
        s_page_runtime[s_current_page].leave_ms = now;
    }

    /* 如果当前页面不是目标页面，才切换页面 */
    if (lv_scr_act() != *(page_def->screen))
    {
        lv_scr_load_anim(*(page_def->screen), animation, UI_NAVIGATION_ANIM_MS, 0U, false);
    }
    s_current_page = page; // 更新当前页面
    s_page_runtime[page].state = UI_PAGE_STATE_ACTIVE;
    s_page_runtime[page].last_active_ms = now;
    s_page_runtime[page].leave_ms = 0U;
    s_last_transition_ms = now;
    if (page_def->on_enter != NULL)
    {
        page_def->on_enter(); /* on_enter 放在加载之后，保证回调里 lv_scr_act() 已经是目标页 */
    }

    return true;
}

/** @brief 页面跳转：忽略非法页面和重复页面，目标页加载成功后再记录返回路径
 *  @param page 要跳转的页面索引
 *  @return true 表示已成功切换到目标页
 */
bool UiNavigation_GoTo(UiPage_t page)
{
    UiPage_t previous_page; // 上一页索引

    if ((page >= UI_PAGE_COUNT) || (page == s_current_page))
    {
        return false;
    }
    if (UiNavigation_IsTransitionBusy() == true)
    {
        return false;
    }

    /* 记录当前页面，准备压栈
     * 加载成功后再压栈，失败时历史保持不变
     */
    previous_page = s_current_page;
    if (UiNavigation_LoadPage(page, UiNavigation_GetAnimation(previous_page, page, UI_NAV_FORWARD)) == false)
    {
        return false;
    }
    UiNavigation_PushHistory(previous_page);

    return true;
}

/** @brief 返回上一页；没有历史记录时回到首页 */
void UiNavigation_Back(void)
{
    UiPage_t previous_page; // 上一页索引

    if (UiNavigation_IsTransitionBusy() == true)
    {
        return;
    }

    /* 如果返回栈为空，回到首页 */
    if (s_history_depth == 0U)
    {
        UiNavigation_GoToHome();
        return;
    }

    /* 从返回栈弹出上一页
     * 加载成功后再出栈，失败时历史保持不变
     */
    previous_page = s_history[s_history_depth - 1U];
    if (UiNavigation_LoadPage(previous_page, UiNavigation_GetAnimation(s_current_page, previous_page, UI_NAV_BACK)) == true)
    {
        s_history_depth--;
    }
}

/** @brief 回到首页，同时清空返回栈 */
static void UiNavigation_GoToHome(void)
{
    if (s_current_page != UI_PAGE_HOME)
    {
        if (UiNavigation_LoadPage(UI_PAGE_HOME, UiNavigation_GetAnimation(s_current_page, UI_PAGE_HOME, UI_NAV_BACK)) == false)
        {
            return;
        }
    }
    s_history_depth = 0U;
}

/* ================ 手势导航 ================ */

/** @brief 手势导航规则（唯一入口，返回值即“是否发生了页面切换”）：
 *         - 首页上滑进入 setting 页面
 *         - 其他页面右滑返回上一页
 *         - 上下滑保留给页面内部滚动，左滑/点击不参与导航
 *  @param gesture 触摸手势
 *  @return true 表示本次手势触发了页面切换，调用方需要取消 LVGL 当前按压
 */
bool UiNavigation_HandleGesture(GestureID_t gesture)
{
    UiPage_t before = s_current_page;

    switch (gesture)
    {
    case RIGHTGLIDE:
        /* 首页没有上一页，右滑不切页 */
        if (s_current_page != UI_PAGE_HOME)
        {
            UiNavigation_Back();
        }
        break;

    case UPGLIDE:
        /* 只有首页把上滑当作导航，其余页面留给内部滚动 */
        if (s_current_page == UI_PAGE_HOME)
        {
            UiNavigation_GoTo(UI_PAGE_SETTING);
        }
        break;

    case DOWNGLIDE:
    case LEFTGLIDE:
    case CLICK:
    case DOUBLECLICK:
    case LONGPRESS:
    case NOGESTURE:
    default:
        break;
    }

    return s_current_page != before;
}

/* ================ 缓存回收与刷新 ================ */

/** @brief 按缓存页数淘汰最久未使用的 READY 页面，标记为 DESTROY_PENDING
 *  @param now 当前毫秒时间戳
 */
static void UiNavigation_EvictCache(uint32_t now)
{
    uint8_t resident = 0U; // 当前占用缓存额度的非常驻页面数
    uint8_t i;
    uint8_t oldest_index;     // 最久未使用的 READY 页面索引
    uint32_t oldest_leave_ms; // 最久未使用的 READY 页面离开时间戳
    bool found;               // 是否找到可淘汰的 READY 页面

    /* 统计当前页之外仍占用缓存额度的非常驻页面数；
     * pinned 页面（Home）不占额度，已待销毁的页面也不再计入。 */
    for (i = 0U; i < (uint8_t)UI_PAGE_COUNT; i++)
    {
        /* 跳过当前页和未加载的页面 */
        if ((i == (uint8_t)s_current_page) || (*(s_pages[i].screen) == NULL))
        {
            continue;
        }
        /* 跳过 pinned 页面 */
        if ((s_pages[i].flags & UI_NAV_PAGE_FLAG_PINNED) != 0U)
        {
            continue;
        }
        /* 跳过已待销毁的页面 */
        if (s_page_runtime[i].state == UI_PAGE_STATE_DESTROY_PENDING)
        {
            continue;
        }
        resident++;
    }

    while (resident > UI_NAV_CACHE_PAGES)
    {
        found = false;
        oldest_index = 0U;
        oldest_leave_ms = 0U;

        for (i = 0U; i < (uint8_t)UI_PAGE_COUNT; i++)
        {
            /* 跳过当前页和未加载的页面 */
            if ((i == (uint8_t)s_current_page) || (*(s_pages[i].screen) == NULL))
            {
                continue;
            }
            /* 跳过 pinned 页面 */
            if ((s_pages[i].flags & UI_NAV_PAGE_FLAG_PINNED) != 0U)
            {
                continue;
            }
            /* 跳过已待销毁的页面 */
            if (s_page_runtime[i].state != UI_PAGE_STATE_READY)
            {
                continue;
            }
            /* 跳过未超过宽限期的页面 */
            if ((uint32_t)(now - s_page_runtime[i].leave_ms) < UI_NAV_DESTROY_DELAY_MS)
            {
                continue;
            }
            /* 更新最久未使用的 READY 页面索引 */
            if ((found == false) ||
                ((int32_t)(s_page_runtime[i].leave_ms - oldest_leave_ms) < 0))
            {
                found = true;
                oldest_index = i;
                oldest_leave_ms = s_page_runtime[i].leave_ms;
            }
        }

        if (found == false)
        {
            break; /* 还有页面处于宽限期或不可淘汰，下次 Tick 再判断 */
        }

        s_page_runtime[oldest_index].state = UI_PAGE_STATE_DESTROY_PENDING; // 标记为待销毁
        resident--;
    }
}

/** @brief 页面状态机周期处理：状态迁移、延迟销毁/缓存淘汰，并执行所有 ACTIVE 页面 on_tick
 *  @note 由显示任务每轮调用，必须在显示任务上下文执行
 */
void UiNavigation_Tick(void)
{
    uint32_t now;
    uint8_t i;

    now = lv_tick_get();

    /* LEAVING 超过宽限期后进入 READY，可被缓存或淘汰 */
    for (i = 0U; i < (uint8_t)UI_PAGE_COUNT; i++)
    {
        if (s_page_runtime[i].state == UI_PAGE_STATE_LEAVING)
        {
            if ((uint32_t)(now - s_page_runtime[i].leave_ms) >= UI_NAV_LEAVING_GRACE_MS)
            {
                s_page_runtime[i].state = UI_PAGE_STATE_READY;
            }
        }
    }

    /* 真正销毁上一轮标记的 DESTROY_PENDING 页面（待销毁页不会是当前活动页） */
    for (i = 0U; i < (uint8_t)UI_PAGE_COUNT; i++)
    {
        if (s_page_runtime[i].state == UI_PAGE_STATE_DESTROY_PENDING)
        {
            UiNavigation_DestroyPageInternal((UiPage_t)i);
        }
    }

    UiNavigation_EvictCache(now);

    /* 驱动所有处于 ACTIVE 状态的页面刷新回调；非活动缓存页不执行 */
    for (i = 0U; i < (uint8_t)UI_PAGE_COUNT; i++)
    {
        if ((s_page_runtime[i].state == UI_PAGE_STATE_ACTIVE) &&
            (s_pages[i].on_tick != NULL))
        {
            s_pages[i].on_tick();
        }
    }
}

/* ================ 全部销毁 ================ */

/** @brief 销毁所有已创建页面并重置导航状态
 *  @note 仅用于关机/重启等停止 UI 的场景，调用后不要继续运行导航或 LVGL
 */
void UiNavigation_DestroyAll(void)
{
    uint8_t i;

    for (i = 0U; i < (uint8_t)UI_PAGE_COUNT; i++)
    {
        UiNavigation_DestroyPageInternal((UiPage_t)i);
    }

    s_history_depth = 0U;
    s_current_page = UI_PAGE_HOME;
}
