#include "lv_port_indev.h"

#include "lcd.h"
#include "task_touch.h"

#include "lvgl/lvgl.h"

static lv_coord_t s_last_x = 0;
static lv_coord_t s_last_y = 0;

/** @brief 限制 X 坐标，防止触摸控制器返回越界值。 */
static lv_coord_t LvPortIndev_ClampX(uint32_t x)
{
    return (lv_coord_t)((x < LCD_WIDTH) ? x : (LCD_WIDTH - 1U));
}

/** @brief 限制 Y 坐标，防止触摸控制器返回越界值。 */
static lv_coord_t LvPortIndev_ClampY(uint32_t y)
{
    return (lv_coord_t)((y < LCD_HEIGHT) ? y : (LCD_HEIGHT - 1U));
}

/** @brief LVGL 输入回调：只读触摸快照。 */
static void LvPortIndev_Read(lv_indev_drv_t *indev_drv, lv_indev_data_t *data)
{
    TaskTouch_State_t touch_state;

    (void)indev_drv;

    if (TaskTouch_GetState(&touch_state) == true)
    {
        /* FingerCount 为 0 或 0xFF 时表示没有有效触摸。 */
        if ((touch_state.FingerCount != 0U) && (touch_state.FingerCount != 0xFFU))
        {
            s_last_x = LvPortIndev_ClampX(touch_state.X_Pos);
            s_last_y = LvPortIndev_ClampY(touch_state.Y_Pos);
            data->state = LV_INDEV_STATE_PRESSED;
        }
        else
        {
            data->state = LV_INDEV_STATE_RELEASED;
        }
    }
    else
    {
        data->state = LV_INDEV_STATE_RELEASED;
    }

    data->point.x = s_last_x;
    data->point.y = s_last_y;
}

/** @brief 注册 LVGL 指针输入设备。 */
void lv_port_indev_init(void)
{
    static lv_indev_drv_t indev_drv;

    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = LvPortIndev_Read;
    (void)lv_indev_drv_register(&indev_drv);
}
