#ifndef __LV_PORT_DISP_H__
#define __LV_PORT_DISP_H__

#ifdef __cplusplus
extern "C"
{
#endif

/* Register the ST7789 display with LVGL. Lcd_Init() must run first. */
void lv_port_disp_init(void);

#ifdef __cplusplus
}
#endif

#endif /* __LV_PORT_DISP_H__ */
