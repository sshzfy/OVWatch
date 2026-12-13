#include "ui_navigation.h"

#include "ui.h"
#include "ui_view.h"

#include "lvgl/lvgl.h"

#include <string.h>

#define UI_NAVIGATION_HISTORY_DEPTH 6U // 最多保存 6 层返回路径
#define UI_NAVIGATION_ANIM_MS 200U     // 页面切换动画时间，单位毫秒

/* ================ 每个页面需要保存屏幕对象、创建/销毁函数和调试名称 ================ */
typedef struct
{
    lv_obj_t **screen;     // 页面屏幕对象指针,使用二级指针存储屏幕对象,避免编译期取到的 NULL（ui_Home_screen_init 未运行时）无法修改
    void (*init)(void);    // 页面初始化函数指针
    void (*destroy)(void); // 页面销毁函数指针
    const char *name;      // 页面名称
} UiNavigation_PageDef_t;

static const UiNavigation_PageDef_t s_pages[UI_PAGE_COUNT] =
    {
        {&ui_Home, ui_Home_screen_init, ui_Home_screen_destroy, "Home"},
        {&ui_Setting, ui_Setting_screen_init, ui_Setting_screen_destroy, "Setting"},
        {&ui_Clock, ui_Clock_screen_init, ui_Clock_screen_destroy, "Clock"},
        {&ui_Calendar, ui_Calendar_screen_init, ui_Calendar_screen_destroy, "Calendar"},
        {&ui_Timer, ui_Timer_screen_init, ui_Timer_screen_destroy, "Timer"},
        {&ui_Environment, ui_Environment_screen_init, ui_Environment_screen_destroy, "Environment"},
        {&ui_Heartrate, ui_Heartrate_screen_init, ui_Heartrate_screen_destroy, "Heartrate"},
        {&ui_Compass, ui_Compass_screen_init, ui_Compass_screen_destroy, "Compass"},
        {&ui_Config, ui_Config_screen_init, ui_Config_screen_destroy, "Config"},
        {&ui_Info, ui_Info_screen_init, ui_Info_screen_destroy, "Info"},
        {&ui_TouchCal, ui_TouchCal_screen_init, ui_TouchCal_screen_destroy, "TouchCal"}};

static UiPage_t s_current_page = UI_PAGE_HOME;          // 当前显示的页面
static UiPage_t s_history[UI_NAVIGATION_HISTORY_DEPTH]; // 返回路径栈
static uint8_t s_history_depth = 0U;                    // 当前栈深度
static bool s_initialized = false;                      // 导航层是否已经初始化
static bool s_save_request = false;                     // 离开设置页后是否有待落盘的请求

/* ================ 导航方向 ================ */
typedef enum
{
    UI_NAV_FORWARD = 0,
    UI_NAV_BACK
} UiNavigation_Direction_t;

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
        return LV_SCR_LOAD_ANIM_OVER_BOTTOM;
    }

    if (direction == UI_NAV_BACK)
    {
        if ((from_page != UI_PAGE_HOME) && (to_page == UI_PAGE_SETTING))
        {
            return LV_SCR_LOAD_ANIM_OVER_RIGHT;
        }
    }
    else
    {
        if ((from_page == UI_PAGE_HOME) && (to_page == UI_PAGE_SETTING))
        {
            return LV_SCR_LOAD_ANIM_OVER_TOP;
        }
        if ((from_page == UI_PAGE_SETTING) && (to_page != UI_PAGE_HOME))
        {
            return LV_SCR_LOAD_ANIM_OVER_LEFT;
        }
    }

    return LV_SCR_LOAD_ANIM_FADE_ON;
}
/** @brief LVGL 当前显示
 *  @param page 要显示的页面索引
 *  @param animation 切页动画类型
 */
static void UiNavigation_LoadPage(UiPage_t page, lv_scr_load_anim_t animation)
{
    const UiNavigation_PageDef_t *page_def; // 页面定义指针

    if (page >= UI_PAGE_COUNT)
    {
        return;
    }

    page_def = &s_pages[page];

    /* 离开设置页时只置一个待落盘标志；真正的通知由显示任务消费后发出 */
    if ((s_current_page == UI_PAGE_CONFIG) && (page != UI_PAGE_CONFIG))
    {
        s_save_request = true;
    }

    /* 值初始化了 Home 页面，后续页面切换需要初始化屏幕对象 */
    if (*page_def->screen == NULL)
    {
        page_def->init();
    }

    if (*page_def->screen == NULL)
    {
        return; /* 页面初始化失败，不切换 */
    }

    if (page == UI_PAGE_CLOCK)
    {
        UiClockDateView_LoadClockDateEditor();
    }
    else if (page == UI_PAGE_ENVIRONMENT)
    {
        UiSensorView_LoadEnvironmentPage();
    }
    else if (page == UI_PAGE_CONFIG)
    {
        UiConfigView_Load();
    }

    /* 如果当前页面不是目标页面，才切换页面 */
    if (lv_scr_act() != *page_def->screen)
    {
        lv_scr_load_anim(*page_def->screen, animation, UI_NAVIGATION_ANIM_MS, 0U, false);
    }

    s_current_page = page; // 更新当前页面
}

/** @brief 销毁指定页面，释放其 LVGL 对象并清空屏幕指针
 *  @param page 要销毁的页面索引
 *  @note 当前无调用者：页面一旦创建就常驻 LVGL 内存池。
 *        保留为页面回收的入口，接入回收策略时由导航层调用。
 */
void UiNavigation_DestroyPage(UiPage_t page)
{
    const UiNavigation_PageDef_t *page_def; // 页面定义指针

    if ((s_initialized == false) || (page >= UI_PAGE_COUNT))
    {
        return;
    }

    page_def = &s_pages[page];

    /* 如果页面已经初始化了，才调用销毁函数 */
    if (*page_def->screen != NULL)
    {
        page_def->destroy();
        *page_def->screen = NULL;
    }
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

/** @brief 初始化导航状态 */
void UiNavigation_Init(void)
{
    s_current_page = UI_PAGE_HOME;
    s_history_depth = 0U;
    s_initialized = true;
    s_save_request = false;
}

/** @brief 取走"离开设置页需落盘"请求；没有请求时返回 false
 *  @note 由显示任务每轮消费，UI 层不直接依赖任务层 */
bool UiNavigation_ConsumeSaveRequest(void)
{
    bool requested = s_save_request;

    s_save_request = false;
    return requested;
}

/** @brief 页面跳转：忽略非法页面和重复页面，并记录返回路径 */
void UiNavigation_GoTo(UiPage_t page)
{
    if ((s_initialized == false) || (page >= UI_PAGE_COUNT) || (page == s_current_page))
    {
        return;
    }

    UiNavigation_PushHistory(s_current_page);                                                     /* 压入当前页面到返回栈，记录返回路径 */
    UiNavigation_LoadPage(page, UiNavigation_GetAnimation(s_current_page, page, UI_NAV_FORWARD)); /* 加载目标页面 */
}

/** @brief 返回上一页；没有历史记录时回到首页 */
void UiNavigation_Back(void)
{
    UiPage_t previous_page; // 上一页索引

    if (s_initialized == false)
    {
        return;
    }

    /* 如果返回栈为空，回到首页 */
    if (s_history_depth == 0U)
    {
        UiNavigation_GoToHome();
        return;
    }

    s_history_depth--;
    previous_page = s_history[s_history_depth];
    UiNavigation_LoadPage(previous_page, UiNavigation_GetAnimation(s_current_page, previous_page, UI_NAV_BACK));
}

/** @brief 回到首页，同时清空返回栈 */
void UiNavigation_GoToHome(void)
{
    if (s_initialized == false)
    {
        return;
    }

    s_history_depth = 0U;
    if (s_current_page != UI_PAGE_HOME)
    {
        UiNavigation_LoadPage(UI_PAGE_HOME, UiNavigation_GetAnimation(s_current_page, UI_PAGE_HOME, UI_NAV_BACK));
    }
}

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

    if (s_initialized == false)
    {
        return false;
    }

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
