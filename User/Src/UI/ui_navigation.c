#include "ui_navigation.h"

#include "ui.h"
#include "ui_view.h"
#include "app_settings.h"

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
        {&ui_Home,        ui_Home_screen_init, ui_Home_screen_destroy,               "Home"},
        {&ui_Setting,     ui_Setting_screen_init, ui_Setting_screen_destroy,         "Setting"},
        {&ui_Clock,       ui_Clock_screen_init, ui_Clock_screen_destroy,             "Clock"},
        {&ui_Calendar,    ui_Calendar_screen_init, ui_Calendar_screen_destroy,       "Calendar"},
        {&ui_Timer,       ui_Timer_screen_init, ui_Timer_screen_destroy,             "Timer"},    
        {&ui_Environment, ui_Environment_screen_init, ui_Environment_screen_destroy, "Environment"},
        {&ui_Heartrate,   ui_Heartrate_screen_init, ui_Heartrate_screen_destroy,     "Heartrate"},
        {&ui_Compass,     ui_Compass_screen_init, ui_Compass_screen_destroy,         "Compass"},
        {&ui_Config,      ui_Config_screen_init, ui_Config_screen_destroy,           "Config"},
        {&ui_Info,        ui_Info_screen_init, ui_Info_screen_destroy,               "Info"}, 
        {&ui_TouchCal,    ui_TouchCal_screen_init, ui_TouchCal_screen_destroy,       "TouchCal"}};

static UiPage_t s_current_page = UI_PAGE_HOME;          // 当前显示的页面
static UiPage_t s_history[UI_NAVIGATION_HISTORY_DEPTH]; // 返回路径栈
static uint8_t s_history_depth = 0U;                    // 当前栈深度
static bool s_initialized = false;                      // 导航层是否已经初始化

/* ================ 导航方向 ================ */
typedef enum
{
    UI_NAV_FORWARD = 0,
    UI_NAV_BACK
} UiNavigation_Direction_t;

/** @brief 根据来源页、目标页和导航方向选择切页动画 */
static lv_scr_load_anim_t UiNavigation_GetAnimation(UiPage_t from_page, UiPage_t to_page,
                                                    UiNavigation_Direction_t direction)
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
 */
static void UiNavigation_LoadPage(UiPage_t page, lv_scr_load_anim_t animation)
{
    const UiNavigation_PageDef_t *page_def; // 页面定义指针

    if (page >= UI_PAGE_COUNT)
    {
        return;
    }

    page_def = &s_pages[page];

    /* 离开设置页时把待保存的修改写入 EEPROM
     * 只在离开 Config 的那一次跳转落盘，滑块拖动过程中不产生写操作 */
    if ((s_current_page == UI_PAGE_CONFIG) && (page != UI_PAGE_CONFIG))
    {
        (void)AppSettings_Flush();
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

static void UiNavigation_DestroyPage(UiPage_t page)
{
    const UiNavigation_PageDef_t *page_def; // 页面定义指针

    if (page >= UI_PAGE_COUNT)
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

/** @brief 判断手势是否会触发页面切换
 *  @param gesture 触摸手势
 *  @return true 表示该手势会导致页面切换，显示任务需要取消当前按压
 */
bool UiNavigation_GestureChangesPage(GestureID_t gesture)
{
    if (s_initialized == false)
    {
        return false;
    }

    /* 右滑返回：首页没有上一页，不切换页面 */
    if (gesture == RIGHTGLIDE)
    {
        return s_current_page != UI_PAGE_HOME;
    }

    /* 上滑进入菜单：只在首页作为页面导航使用 */
    if (gesture == UPGLIDE)
    {
        return s_current_page == UI_PAGE_HOME;
    }

    /* 其余手势保留给页面内部滚动或点击，不取消 LVGL 按压 */
    return false;
}

/** @brief 手势导航规则：
 *         - 首页上滑进入setting页面
 *         - 其他页面右滑返回上一页
 *         - 上下滑保留给页面内部滚动，左滑暂不使用
 */
void UiNavigation_HandleGesture(GestureID_t gesture)
{
    switch (gesture)
    {
    case RIGHTGLIDE:
        if (s_current_page == UI_PAGE_HOME)
        {
            /* home 页右滑为空操作 */
        }
        else
        {
            UiNavigation_Back();
        }
        break;

    case UPGLIDE:
        if (s_current_page == UI_PAGE_HOME)
        {
            UiNavigation_GoTo(UI_PAGE_SETTING);
        }
        else
        {
            /* 其他页面上滑为空操作或保留给页面内部滚动 */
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
}

/** @brief 获取当前显示的页面 */
UiPage_t UiNavigation_GetCurrentPage(void)
{
    return s_current_page;
}
