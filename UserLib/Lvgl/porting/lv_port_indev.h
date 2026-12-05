#ifndef __LV_PORT_INDEV_H__
#define __LV_PORT_INDEV_H__

#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

    void lv_port_indev_init(void);
    void lv_port_indev_cancel_press(void);
    bool lv_port_indev_slider_drag_active(void);

#ifdef __cplusplus
}
#endif

#endif /* __LV_PORT_INDEV_H__ */
