#include "lv_port_indev.h"

#include "lcd.h"
#include "task_input.h"

#include "lvgl/lvgl.h"

static lv_coord_t s_last_point_x = 0;
static lv_coord_t s_last_point_y = 0;
static lv_indev_t *s_touch_indev = NULL; // LVGL 指针输入设备

/** @brief 限制 X 坐标，防止触摸控制器返回越界值 */
static lv_coord_t LvPortIndev_ClampX(uint32_t x_coordinate)
{
    return (lv_coord_t)((x_coordinate < LCD_WIDTH) ? x_coordinate : (LCD_WIDTH - 1U));
}

/** @brief 限制 Y 坐标，防止触摸控制器返回越界值 */
static lv_coord_t LvPortIndev_ClampY(uint32_t y_coordinate)
{
    return (lv_coord_t)((y_coordinate < LCD_HEIGHT) ? y_coordinate : (LCD_HEIGHT - 1U));
}

/** @brief LVGL 输入回调：只读触摸快照 */
static void LvPortIndev_Read(lv_indev_drv_t *indev_driver, lv_indev_data_t *indev_data)
{
    TaskInput_TouchState_t touch_state;

    (void)indev_driver;

    if (TaskInput_GetTouchState(&touch_state) == true)
    {
        /* finger_count 为 0 或 0xFF 时表示没有有效触摸 */
        if ((touch_state.finger_count != 0U) && (touch_state.finger_count != 0xFFU))
        {
            s_last_point_x = LvPortIndev_ClampX(touch_state.x_position);
            s_last_point_y = LvPortIndev_ClampY(touch_state.y_position);
            indev_data->state = LV_INDEV_STATE_PRESSED;
        }
        else
        {
            indev_data->state = LV_INDEV_STATE_RELEASED;
        }
    }
    else
    {
        indev_data->state = LV_INDEV_STATE_RELEASED;
    }

    indev_data->point.x = s_last_point_x;
    indev_data->point.y = s_last_point_y;
}

/** @brief 注册 LVGL 指针输入设备 */
void lv_port_indev_init(void)
{
    static lv_indev_drv_t indev_driver;

    lv_indev_drv_init(&indev_driver);
    indev_driver.type = LV_INDEV_TYPE_POINTER;
    indev_driver.read_cb = LvPortIndev_Read;
    s_touch_indev = lv_indev_drv_register(&indev_driver);
}

/** @brief 取消当前指针输入设备的按下状态用于处理触摸控制器的松手事件 */
void lv_port_indev_cancel_press(void)
{
    if (s_touch_indev != NULL)
    {
        /* 下一次读到松手时只发送 PRESS_LOST，不再生成 CLICKED */
        lv_indev_wait_release(s_touch_indev);
    }
}

/** @brief 判断当前按压是否落在亮度滑块上
 *         CST816 会把“向右拖动滑块”识别成 RIGHTGLIDE，与右滑返回冲突；
 *         此时手势应交给滑块本身，不能触发页面导航
 *  @return true 表示指针正按住滑块，调用方应忽略本次滑动手势
 */
bool lv_port_indev_slider_drag_active(void)
{
    lv_obj_t *pressed_obj;

    if (s_touch_indev == NULL)
    {
        return false;
    }

    /* 当前激活的对象 */
    pressed_obj = s_touch_indev->proc.types.pointer.act_obj;

    return (pressed_obj != NULL) && (lv_obj_check_type(pressed_obj, &lv_slider_class) == true);
}
