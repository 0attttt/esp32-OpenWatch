#include "ui_router.h"
#include "hw_board.h"
#include "net_config.h"
#include "watch_theme.h"

#include <stdio.h>

static void on_back(lv_event_t *e) {
    (void)e;
    ui_navigate(SCR_LAUNCHER);
}

static void on_jump(lv_event_t *e) {
    screen_id_t target = (screen_id_t)(intptr_t)lv_event_get_user_data(e);
    hw_motor_pulse(14);
    ui_navigate(target);
}

static lv_obj_t *make_widget_card(lv_obj_t *parent, const char *title, const char *value,
                                  const char *sub, uint32_t accent, screen_id_t target) {
    lv_obj_t *card = lv_button_create(parent);
    lv_obj_set_size(card, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 104);
    lv_obj_set_style_bg_color(card, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_radius(card, 24, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, 18, 0);
    lv_obj_add_event_cb(card, on_jump, LV_EVENT_CLICKED, (void *)(intptr_t)target);

    lv_obj_t *lt = lv_label_create(card);
    lv_label_set_text(lt, title);
    lv_obj_set_style_text_color(lt, lv_color_hex(accent), 0);
    lv_obj_set_style_text_font(lt, &lv_font_montserrat_14, 0);
    lv_obj_align(lt, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *lv = lv_label_create(card);
    lv_label_set_text(lv, value);
    lv_obj_set_style_text_color(lv, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(lv, &lv_font_montserrat_28, 0);
    lv_obj_align(lv, LV_ALIGN_LEFT_MID, 0, 10);

    lv_obj_t *ls = lv_label_create(card);
    lv_label_set_text(ls, sub);
    lv_obj_set_style_text_color(ls, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(ls, &lv_font_montserrat_14, 0);
    lv_obj_align(ls, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

    return card;
}

void scr_widgets_create(lv_obj_t *scr) {
    watch_create_header(scr, LV_SYMBOL_LEFT " Apps", on_back, "Widgets", NULL, NULL);

    lv_obj_t *col = lv_obj_create(scr);
    lv_obj_set_size(col, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 360);
    lv_obj_align(col, LV_ALIGN_TOP_MID, 0, 74);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_set_style_pad_all(col, 0, 0);
    lv_obj_set_style_pad_row(col, 14, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(col, LV_OBJ_FLAG_SCROLLABLE);

    uint32_t steps = hw_imu_get_steps();
    char sbuf[24];
    snprintf(sbuf, sizeof(sbuf), "%lu steps", (unsigned long)steps);
    make_widget_card(col, "ACTIVITY", sbuf, "Goal 8,000 >", 0xFF2E63, SCR_STEPS);

    watch_cfg_t cfg;
    net_cfg_get(&cfg);
    make_widget_card(col, "WEATHER", "30 C", cfg.city[0] ? cfg.city : "Bangkok", COL_CYAN, SCR_WEATHER);

    char abuf[24];
    if (cfg.alarm_en) snprintf(abuf, sizeof(abuf), "%02u:%02u", cfg.alarm_hr, cfg.alarm_min);
    else              snprintf(abuf, sizeof(abuf), "Alarm OFF");
    make_widget_card(col, "NEXT ALARM", abuf, cfg.alarm_en ? "Enabled >" : "Disabled >", COL_ORANGE, SCR_CLOCK);
}

void scr_widgets_destroy(void) {
}
