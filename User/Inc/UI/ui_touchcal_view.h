#ifndef __UI_TOUCHCAL_VIEW_H__
#define __UI_TOUCHCAL_VIEW_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>

    /* ================ 触摸校准页视图 ================ */

    void UiTouchCalView_Load(void);
    bool UiTouchCalView_Start(void);
    void UiTouchCalView_OnClick(void);
    void UiTouchCalView_Deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* __UI_TOUCHCAL_VIEW_H__ */
