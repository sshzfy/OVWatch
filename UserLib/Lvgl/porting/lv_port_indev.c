#include "lv_port_indev.h"

#include "lcd.h"
#include "touch.h"

#include "lvgl/lvgl.h"

static lv_coord_t s_last_x = 0;
static lv_coord_t s_last_y = 0;

static lv_coord_t LvPortIndev_ClampX(uint32_t x)
{
    return (lv_coord_t)((x < LCD_WIDTH) ? x : (LCD_WIDTH - 1U));
}

static lv_coord_t LvPortIndev_ClampY(uint32_t y)
{
    return (lv_coord_t)((y < LCD_HEIGHT) ? y : (LCD_HEIGHT - 1U));
}

static void LvPortIndev_Read(lv_indev_drv_t *indev_drv, lv_indev_data_t *data)
{
    CST816_Info_t info;
    uint8_t finger_num;

    (void)indev_drv;

    if (Touch_Read(&info) == 0U)
    {
        finger_num = Touch_GetFingerNum();
        if ((finger_num != 0U) && (finger_num != 0xFFU))
        {
            s_last_x = LvPortIndev_ClampX(info.X_Pos);
            s_last_y = LvPortIndev_ClampY(info.Y_Pos);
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

void lv_port_indev_init(void)
{
    static lv_indev_drv_t indev_drv;

    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = LvPortIndev_Read;
    (void)lv_indev_drv_register(&indev_drv);
}
