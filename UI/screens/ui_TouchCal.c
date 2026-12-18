#include "ui_TouchCal.h"

#include "ui.h"
#include "ui_touchcal_view.h"

lv_obj_t *ui_TouchCal = NULL;
lv_obj_t *ui_TouchCalInstructionLabel = NULL;
lv_obj_t *ui_TouchCalTargetBox = NULL;
lv_obj_t *ui_TouchCalRedDot = NULL;
lv_obj_t *ui_TouchCalProgressLabel = NULL;

// event funtions
void ui_event_TouchCalClicked(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED)
    {
        UiTouchCalView_OnClick();
    }
}

// build funtions

void ui_TouchCal_screen_init(void)
{
    if (ui_TouchCal != NULL)
    {
        return;
    }

    ui_TouchCal = lv_obj_create(NULL);
    lv_obj_clear_flag(ui_TouchCal, LV_OBJ_FLAG_SCROLLABLE); /// Flags
    lv_obj_add_flag(ui_TouchCal, LV_OBJ_FLAG_CLICKABLE);    /// Flags
    lv_obj_set_style_bg_color(ui_TouchCal, lv_color_hex(0x000000), 0U);
    lv_obj_set_style_bg_opa(ui_TouchCal, LV_OPA_COVER, 0U);
    lv_obj_set_style_border_width(ui_TouchCal, 0, 0U);

    ui_TouchCalInstructionLabel = lv_label_create(ui_TouchCal);
    lv_obj_set_width(ui_TouchCalInstructionLabel, 220);
    lv_label_set_text(ui_TouchCalInstructionLabel, "点击红点区域5次");
    lv_obj_set_style_text_align(ui_TouchCalInstructionLabel, LV_TEXT_ALIGN_CENTER, 0U);
    lv_obj_align(ui_TouchCalInstructionLabel, LV_ALIGN_TOP_MID, 0, 38);
    lv_obj_set_style_text_color(ui_TouchCalInstructionLabel, lv_color_hex(0xFFFFFF), 0U);
    lv_obj_set_style_text_font(ui_TouchCalInstructionLabel, &ui_font_Cn16, 0U);
    lv_obj_clear_flag(ui_TouchCalInstructionLabel, LV_OBJ_FLAG_CLICKABLE); /// Flags

    ui_TouchCalTargetBox = lv_obj_create(ui_TouchCal);
    lv_obj_align(ui_TouchCalTargetBox, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(ui_TouchCalTargetBox, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE); /// Flags
    lv_obj_set_style_bg_opa(ui_TouchCalTargetBox, LV_OPA_TRANSP, 0U);
    lv_obj_set_style_border_width(ui_TouchCalTargetBox, 2, 0U);
    lv_obj_set_style_border_color(ui_TouchCalTargetBox, lv_color_hex(0x666666), 0U);
    lv_obj_set_style_radius(ui_TouchCalTargetBox, 8, 0U);

    ui_TouchCalRedDot = lv_obj_create(ui_TouchCal);
    lv_obj_set_size(ui_TouchCalRedDot, 18, 18);
    lv_obj_align(ui_TouchCalRedDot, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(ui_TouchCalRedDot, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE); /// Flags
    lv_obj_set_style_border_width(ui_TouchCalRedDot, 0, 0U);
    lv_obj_set_style_radius(ui_TouchCalRedDot, LV_RADIUS_CIRCLE, 0U);
    lv_obj_set_style_bg_opa(ui_TouchCalRedDot, LV_OPA_COVER, 0U);
    lv_obj_set_style_bg_color(ui_TouchCalRedDot, lv_color_hex(0xFF0000), 0U);

    ui_TouchCalProgressLabel = lv_label_create(ui_TouchCal);
    lv_obj_align(ui_TouchCalProgressLabel, LV_ALIGN_TOP_MID, 0, 220);
    lv_obj_set_style_text_color(ui_TouchCalProgressLabel, lv_color_hex(0xFFFFFF), 0U);
    lv_obj_set_style_text_font(ui_TouchCalProgressLabel, &ui_font_Cn32, 0U);
    lv_obj_clear_flag(ui_TouchCalProgressLabel, LV_OBJ_FLAG_CLICKABLE); /// Flags

    lv_obj_add_event_cb(ui_TouchCal, ui_event_TouchCalClicked, LV_EVENT_CLICKED, NULL);
}

void ui_TouchCal_screen_destroy(void)
{
    UiTouchCalView_Deinit();

    if (ui_TouchCal != NULL)
    {
        lv_obj_del(ui_TouchCal);
    }

    ui_TouchCal = NULL;
    ui_TouchCalInstructionLabel = NULL;
    ui_TouchCalTargetBox = NULL;
    ui_TouchCalRedDot = NULL;
    ui_TouchCalProgressLabel = NULL;
}
