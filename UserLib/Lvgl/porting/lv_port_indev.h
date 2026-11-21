#ifndef __LV_PORT_INDEV_H__
#define __LV_PORT_INDEV_H__

#ifdef __cplusplus
extern "C"
{
#endif

/* Register the CST816 touch controller with LVGL. Touch_Init() must run first. */
void lv_port_indev_init(void);

#ifdef __cplusplus
}
#endif

#endif /* __LV_PORT_INDEV_H__ */
