#include "ui_router.h"
#include "hw_board.h"
#include "omni_return.h"
#include "watch_theme.h"

#include <stdio.h>

static lv_timer_t *s_timer      = NULL;
static lv_obj_t   *s_lbl_batt   = NULL;
static lv_obj_t   *s_lbl_bright = NULL;
static lv_obj_t   *s_btn_vib    = NULL;
static lv_obj_t   *s_btn_sil    = NULL;
static lv_obj_t   *s_btn_wifi   = NULL;
static lv_obj_t   *s_btn_ble    = NULL;

static void refresh_toggles(void) {
    hw_radio_mode_t r = hw_get_radio_mode();
    if (s_btn_vib) {
        lv_obj_set_style_bg_color(s_btn_vib,
            lv_color_hex(hw_get_vibrate() ? COL_GREEN : COL_CARD2), 0);
    }
    if (s_btn_sil) {
        lv_obj_set_style_bg_color(s_btn_sil,
            lv_color_hex(hw_get_silent() ? COL_AMBER : COL_CARD2), 0);
    }
    if (s_btn_wifi) {
        lv_obj_set_style_bg_color(s_btn_wifi,
            lv_color_hex(r == RADIO_WIFI ? COL_BLUE : COL_CARD2), 0);
    }
    if (s_btn_ble) {
        lv_obj_set_style_bg_color(s_btn_ble,
            lv_color_hex(r == RADIO_BLE ? COL_CYAN : COL_CARD2), 0);
    }
}

static void refresh_batt(void) {
    if (!s_lbl_batt) return;
    hw_pwr_t pwr;
    hw_pwr_get(&pwr);
    char buf[16];
    snprintf(buf, sizeof(buf), "%d%%", pwr.batt_pct);
    lv_label_set_text(s_lbl_batt, buf);
}

static void on_back(lv_event_t *e) {
    (void)e;
    ui_navigate(SCR_WATCHFACE);
}

static void on_bright_changed(lv_event_t *e) {
    lv_obj_t *slider = lv_event_get_target(e);
    int val = (int)lv_slider_get_value(slider);
    hw_set_brightness(val);
    if (s_lbl_bright) {
        char buf[24];
        snprintf(buf, sizeof(buf), "Brightness  %d%%", val);
        lv_label_set_text(s_lbl_bright, buf);
    }
}

static void on_vib_cb(lv_event_t *e) {
    (void)e;
    hw_set_vibrate(!hw_get_vibrate());
    hw_motor_pulse(25);
    refresh_toggles();
}

static void on_sil_cb(lv_event_t *e) {
    (void)e;
    hw_set_silent(!hw_get_silent());
    refresh_toggles();
}

static void on_wifi_cb(lv_event_t *e) {
    (void)e;
    hw_radio_mode_t cur = hw_get_radio_mode();
    /* Mutual exclusion: enabling Wi-Fi turns off BLE */
    hw_set_radio_mode(cur == RADIO_WIFI ? RADIO_OFF : RADIO_WIFI);
    hw_motor_pulse(20);
    refresh_toggles();
}

static void on_ble_cb(lv_event_t *e) {
    (void)e;
    hw_radio_mode_t cur = hw_get_radio_mode();
    /* Mutual exclusion: enabling BLE turns off Wi-Fi */
    hw_set_radio_mode(cur == RADIO_BLE ? RADIO_OFF : RADIO_BLE);
    hw_motor_pulse(20);
    refresh_toggles();
}

static void on_omni_cb(lv_event_t *e) {
    (void)e;
    omni_return_to_launcher();
}

static void timer_cb(lv_timer_t *t) {
    (void)t;
    refresh_batt();
}

static lv_obj_t *make_tile(lv_obj_t *parent, const char *txt, lv_event_cb_t cb) {
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, 170, 74);
    lv_obj_set_style_bg_color(btn, lv_color_hex(COL_CARD2), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_radius(btn, 22, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, txt);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
    lv_obj_center(lbl);
    return btn;
}

void scr_control_center_create(lv_obj_t *scr) {
    watch_create_header(scr, LV_SYMBOL_CLOSE " Back", on_back, "Control", "86%", &s_lbl_batt);
    refresh_batt();

    /* Brightness Card */
    lv_obj_t *bcard = lv_obj_create(scr);
    lv_obj_set_size(bcard, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 94);
    lv_obj_align(bcard, LV_ALIGN_TOP_MID, 0, 78);
    lv_obj_set_style_bg_color(bcard, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(bcard, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(bcard, 0, 0);
    lv_obj_set_style_radius(bcard, 22, 0);
    lv_obj_set_style_pad_hor(bcard, 20, 0);
    lv_obj_set_style_pad_ver(bcard, 14, 0);
    lv_obj_remove_flag(bcard, LV_OBJ_FLAG_SCROLLABLE);

    int bval = hw_get_brightness();
    char bbuf[24];
    snprintf(bbuf, sizeof(bbuf), "Brightness  %d%%", bval);
    s_lbl_bright = lv_label_create(bcard);
    lv_label_set_text(s_lbl_bright, bbuf);
    lv_obj_set_style_text_color(s_lbl_bright, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_lbl_bright, &lv_font_montserrat_16, 0);
    lv_obj_align(s_lbl_bright, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *slider = lv_slider_create(bcard);
    lv_obj_set_size(slider, 314, 18);
    lv_obj_align(slider, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_slider_set_range(slider, 10, 100);
    lv_slider_set_value(slider, bval, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider, lv_color_hex(COL_CARD2), LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(COL_AMBER), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(COL_TEXT), LV_PART_KNOB);
    lv_obj_add_event_cb(slider, on_bright_changed, LV_EVENT_VALUE_CHANGED, NULL);

    /* 2x2 Toggle Grid */
    lv_obj_t *grid = lv_obj_create(scr);
    lv_obj_set_size(grid, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 170);
    lv_obj_align(grid, LV_ALIGN_TOP_MID, 0, 190);
    lv_obj_set_style_bg_opa(grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(grid, 0, 0);
    lv_obj_set_style_pad_all(grid, 0, 0);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(grid, 14, 0);
    lv_obj_set_style_pad_column(grid, 14, 0);
    lv_obj_remove_flag(grid, LV_OBJ_FLAG_SCROLLABLE);

    s_btn_vib  = make_tile(grid, "Vibrate",  on_vib_cb);
    s_btn_sil  = make_tile(grid, "Silent",   on_sil_cb);
    s_btn_wifi = make_tile(grid, "Wi-Fi",    on_wifi_cb);
    s_btn_ble  = make_tile(grid, "BLE Sync", on_ble_cb);

    refresh_toggles();

    /* Bottom safe-zone pill button: Return to Omni */
    lv_obj_t *btn_omni = watch_create_pill_btn(scr, "Return to Omni", COL_RED,
                                               WATCH_DISP_W - (WATCH_SAFE_BTN_X * 2), 56,
                                               on_omni_cb);
    lv_obj_align(btn_omni, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);

    s_timer = lv_timer_create(timer_cb, 3000, NULL);
}

void scr_control_center_destroy(void) {
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_lbl_batt = NULL;
    s_lbl_bright = NULL;
    s_btn_vib = NULL;
    s_btn_sil = NULL;
    s_btn_wifi = NULL;
    s_btn_ble = NULL;
}
