#include "ui_router.h"
#include "hw_board.h"
#include "net_config.h"
#include "watch_theme.h"

#include <stdio.h>

typedef enum {
    TAB_ALARM = 0,
    TAB_STOP,
    TAB_TIMER
} clock_tab_t;

static clock_tab_t s_tab = TAB_ALARM;

/* Editable Alarm (persisted to NVS via net_config) */
static uint8_t     s_alm_hr   = 7;
static uint8_t     s_alm_min  = 0;
static bool        s_alm_en   = true;
static uint8_t     s_last_trig_min = 255;
static lv_timer_t *s_alm_chk  = NULL;
static lv_obj_t   *s_lbl_alm  = NULL;
static lv_obj_t   *s_sw_alm   = NULL;

/* Stopwatch */
static lv_timer_t *s_sw_timer     = NULL;
static bool        s_sw_running   = false;
static uint32_t    s_sw_ms        = 0;
static int         s_lap_count    = 0;
static lv_obj_t   *s_lbl_sw       = NULL;
static lv_obj_t   *s_lbl_sw_start = NULL;
static lv_obj_t   *s_btn_sw_start = NULL;
static lv_obj_t   *s_lap_list     = NULL;

/* Timer with Presets */
static int         s_tmr_total_sec = 600;
static int         s_tmr_rem_sec   = 600;
static bool        s_tmr_running   = false;
static lv_timer_t *s_tmr_timer     = NULL;
static lv_obj_t   *s_arc_tmr       = NULL;
static lv_obj_t   *s_lbl_tmr       = NULL;
static lv_obj_t   *s_lbl_tmr_start = NULL;
static lv_obj_t   *s_btn_tmr_start = NULL;

static lv_obj_t *s_tab_btns[3];
static lv_obj_t *s_views[3];
static lv_obj_t *s_wake_overlay = NULL;

static void save_alarm_nvs(void) {
    watch_cfg_t cfg;
    net_cfg_get(&cfg);
    cfg.alarm_hr  = s_alm_hr;
    cfg.alarm_min = s_alm_min;
    cfg.alarm_en  = s_alm_en;
    net_cfg_save(&cfg);
}

static void stop_timers(void) {
    if (s_alm_chk)   { lv_timer_delete(s_alm_chk);   s_alm_chk   = NULL; }
    if (s_sw_timer)  { lv_timer_delete(s_sw_timer);  s_sw_timer  = NULL; }
    if (s_tmr_timer) { lv_timer_delete(s_tmr_timer); s_tmr_timer = NULL; }
}

static void on_back(lv_event_t *e) {
    (void)e;
    ui_go_back();
}

static void show_tab(clock_tab_t tab) {
    s_tab = tab;
    for (int i = 0; i < 3; i++) {
        if (s_views[i]) {
            if (i == (int)tab) lv_obj_remove_flag(s_views[i], LV_OBJ_FLAG_HIDDEN);
            else               lv_obj_add_flag(s_views[i], LV_OBJ_FLAG_HIDDEN);
        }
        if (s_tab_btns[i]) {
            lv_obj_set_style_bg_color(s_tab_btns[i],
                lv_color_hex(i == (int)tab ? COL_ORANGE : COL_CARD2), 0);
        }
    }
}

static void on_tab_click(lv_event_t *e) {
    show_tab((clock_tab_t)(int)(intptr_t)lv_event_get_user_data(e));
}

/* --- Wake Up Alert Overlay --- */
static void close_wake_overlay(void) {
    if (s_wake_overlay) {
        lv_obj_delete(s_wake_overlay);
        s_wake_overlay = NULL;
    }
}

static void on_wake_snooze(lv_event_t *e) {
    (void)e;
    s_alm_min = (uint8_t)((s_alm_min + 5) % 60);
    if (s_alm_min < 5) s_alm_hr = (uint8_t)((s_alm_hr + 1) % 24);
    save_alarm_nvs();
    if (s_lbl_alm) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%02u:%02u", s_alm_hr, s_alm_min);
        lv_label_set_text(s_lbl_alm, buf);
    }
    hw_motor_pulse(20);
    close_wake_overlay();
}

static void on_wake_stop(lv_event_t *e) {
    (void)e;
    hw_motor_pulse(20);
    close_wake_overlay();
}

static void open_wake_alert(const char *label_txt) {
    if (s_wake_overlay) return;
    hw_motor_pulse_force(500);

    s_wake_overlay = lv_obj_create(lv_screen_active());
    lv_obj_set_size(s_wake_overlay, WATCH_DISP_W, WATCH_DISP_H);
    lv_obj_center(s_wake_overlay);
    watch_style_screen(s_wake_overlay);

    lv_obj_t *lt = lv_label_create(s_wake_overlay);
    lv_label_set_text(lt, "WAKE UP!");
    lv_obj_set_style_text_color(lt, lv_color_hex(COL_ORANGE), 0);
    lv_obj_set_style_text_font(lt, &lv_font_montserrat_32, 0);
    lv_obj_align(lt, LV_ALIGN_TOP_MID, 0, 110);

    lv_obj_t *ls = lv_label_create(s_wake_overlay);
    lv_label_set_text(ls, label_txt ? label_txt : "Alarm");
    lv_obj_set_style_text_color(ls, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(ls, &lv_font_montserrat_28, 0);
    lv_obj_align(ls, LV_ALIGN_CENTER, 0, -20);

    lv_obj_t *b_snz = watch_create_pill_btn(s_wake_overlay, "Snooze +5m", COL_CARD2,
                                            WATCH_DISP_W - (WATCH_SAFE_BTN_X * 2), 56, on_wake_snooze);
    lv_obj_align(b_snz, LV_ALIGN_BOTTOM_MID, 0, -104);

    lv_obj_t *b_stp = watch_create_pill_btn(s_wake_overlay, "Stop", COL_RED,
                                            WATCH_DISP_W - (WATCH_SAFE_BTN_X * 2), 56, on_wake_stop);
    lv_obj_align(b_stp, LV_ALIGN_BOTTOM_MID, 0, -32);
}

static void refresh_alarm_label(void) {
    if (!s_lbl_alm) return;
    char buf[16];
    snprintf(buf, sizeof(buf), "%02u:%02u", s_alm_hr, s_alm_min);
    lv_label_set_text(s_lbl_alm, buf);
}

static void on_alm_adj(lv_event_t *e) {
    int code = (int)(intptr_t)lv_event_get_user_data(e);
    if (code == 1)      s_alm_hr  = (uint8_t)((s_alm_hr + 1) % 24);
    else if (code == 2) s_alm_hr  = (uint8_t)((s_alm_hr + 23) % 24);
    else if (code == 3) s_alm_min = (uint8_t)((s_alm_min + 1) % 60);
    else if (code == 4) s_alm_min = (uint8_t)((s_alm_min + 59) % 60);
    hw_motor_pulse(12);
    refresh_alarm_label();
}

static void on_alm_sw(lv_event_t *e) {
    lv_obj_t *sw = lv_event_get_target(e);
    s_alm_en = lv_obj_has_state(sw, LV_STATE_CHECKED);
    save_alarm_nvs();
}

static void on_test_wake(lv_event_t *e) {
    (void)e;
    char buf[24];
    snprintf(buf, sizeof(buf), "%02u:%02u Alarm", s_alm_hr, s_alm_min);
    open_wake_alert(buf);
}

static void alm_check_cb(lv_timer_t *t) {
    (void)t;
    if (!s_alm_en || s_wake_overlay) return;
    hw_time_t now;
    hw_rtc_get(&now);
    if (now.hour == s_alm_hr && now.min == s_alm_min && now.sec == 0 && s_last_trig_min != now.min) {
        s_last_trig_min = now.min;
        char buf[24];
        snprintf(buf, sizeof(buf), "%02u:%02u Alarm", s_alm_hr, s_alm_min);
        open_wake_alert(buf);
    } else if (now.min != s_alm_min) {
        s_last_trig_min = 255;
    }
}

/* --- Stopwatch --- */
static void update_sw_label(void) {
    if (!s_lbl_sw) return;
    uint32_t mins = (s_sw_ms / 60000U);
    uint32_t secs = (s_sw_ms / 1000U) % 60U;
    uint32_t cs   = (s_sw_ms % 1000U) / 10U;
    char buf[24];
    snprintf(buf, sizeof(buf), "%02lu:%02lu.%02lu",
             (unsigned long)mins, (unsigned long)secs, (unsigned long)cs);
    lv_label_set_text(s_lbl_sw, buf);
}

static void sw_timer_cb(lv_timer_t *t) {
    (void)t;
    s_sw_ms += 50;
    update_sw_label();
}

static void on_sw_start_stop(lv_event_t *e) {
    (void)e;
    s_sw_running = !s_sw_running;
    if (s_sw_running) {
        if (!s_sw_timer) s_sw_timer = lv_timer_create(sw_timer_cb, 50, NULL);
        lv_label_set_text(s_lbl_sw_start, "Stop");
        lv_obj_set_style_bg_color(s_btn_sw_start, lv_color_hex(COL_RED), 0);
    } else {
        if (s_sw_timer) { lv_timer_delete(s_sw_timer); s_sw_timer = NULL; }
        lv_label_set_text(s_lbl_sw_start, "Start");
        lv_obj_set_style_bg_color(s_btn_sw_start, lv_color_hex(COL_GREEN), 0);
    }
}

static void on_sw_lap_reset(lv_event_t *e) {
    (void)e;
    if (s_sw_running && s_lap_list) {
        s_lap_count++;
        uint32_t mins = (s_sw_ms / 60000U);
        uint32_t secs = (s_sw_ms / 1000U) % 60U;
        uint32_t cs   = (s_sw_ms % 1000U) / 10U;
        char buf[32];
        snprintf(buf, sizeof(buf), "Lap %d    %02lu:%02lu.%02lu",
                 s_lap_count, (unsigned long)mins, (unsigned long)secs, (unsigned long)cs);
        lv_obj_t *l = lv_label_create(s_lap_list);
        lv_label_set_text(l, buf);
        lv_obj_set_style_text_color(l, lv_color_hex(COL_TEXT), 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
        lv_obj_scroll_to_view(l, LV_ANIM_OFF);
    } else {
        s_sw_ms = 0;
        s_lap_count = 0;
        if (s_lap_list) lv_obj_clean(s_lap_list);
        update_sw_label();
    }
}

/* --- Timer --- */
static void update_tmr_ui(void) {
    if (s_lbl_tmr) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%02d:%02d", s_tmr_rem_sec / 60, s_tmr_rem_sec % 60);
        lv_label_set_text(s_lbl_tmr, buf);
    }
    if (s_arc_tmr) {
        lv_arc_set_range(s_arc_tmr, 0, s_tmr_total_sec > 0 ? s_tmr_total_sec : 60);
        lv_arc_set_value(s_arc_tmr, s_tmr_rem_sec);
    }
}

static void tmr_timer_cb(lv_timer_t *t) {
    (void)t;
    if (s_tmr_rem_sec > 0) {
        s_tmr_rem_sec--;
        update_tmr_ui();
    }
    if (s_tmr_rem_sec == 0) {
        s_tmr_running = false;
        if (s_tmr_timer) { lv_timer_delete(s_tmr_timer); s_tmr_timer = NULL; }
        if (s_lbl_tmr_start) lv_label_set_text(s_lbl_tmr_start, "Start");
        if (s_btn_tmr_start) lv_obj_set_style_bg_color(s_btn_tmr_start, lv_color_hex(COL_GREEN), 0);
        open_wake_alert("Timer Done!");
    }
}

static void on_tmr_preset(lv_event_t *e) {
    int mins = (int)(intptr_t)lv_event_get_user_data(e);
    s_tmr_running = false;
    if (s_tmr_timer) { lv_timer_delete(s_tmr_timer); s_tmr_timer = NULL; }
    s_tmr_total_sec = mins * 60;
    s_tmr_rem_sec   = s_tmr_total_sec;
    if (s_lbl_tmr_start) lv_label_set_text(s_lbl_tmr_start, "Start");
    if (s_btn_tmr_start) lv_obj_set_style_bg_color(s_btn_tmr_start, lv_color_hex(COL_GREEN), 0);
    hw_motor_pulse(12);
    update_tmr_ui();
}

static void on_tmr_start_pause(lv_event_t *e) {
    (void)e;
    if (s_tmr_rem_sec == 0) s_tmr_rem_sec = s_tmr_total_sec;
    s_tmr_running = !s_tmr_running;
    if (s_tmr_running) {
        if (!s_tmr_timer) s_tmr_timer = lv_timer_create(tmr_timer_cb, 1000, NULL);
        lv_label_set_text(s_lbl_tmr_start, "Pause");
        lv_obj_set_style_bg_color(s_btn_tmr_start, lv_color_hex(COL_AMBER), 0);
    } else {
        if (s_tmr_timer) { lv_timer_delete(s_tmr_timer); s_tmr_timer = NULL; }
        lv_label_set_text(s_lbl_tmr_start, "Start");
        lv_obj_set_style_bg_color(s_btn_tmr_start, lv_color_hex(COL_GREEN), 0);
    }
}

static void on_tmr_reset(lv_event_t *e) {
    (void)e;
    s_tmr_running = false;
    if (s_tmr_timer) { lv_timer_delete(s_tmr_timer); s_tmr_timer = NULL; }
    s_tmr_rem_sec = s_tmr_total_sec;
    if (s_lbl_tmr_start) lv_label_set_text(s_lbl_tmr_start, "Start");
    if (s_btn_tmr_start) lv_obj_set_style_bg_color(s_btn_tmr_start, lv_color_hex(COL_GREEN), 0);
    update_tmr_ui();
}

static lv_obj_t *make_tab_view(lv_obj_t *scr) {
    lv_obj_t *v = lv_obj_create(scr);
    lv_obj_set_size(v, WATCH_DISP_W, WATCH_DISP_H - 122);
    lv_obj_align(v, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(v, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(v, 0, 0);
    lv_obj_set_style_pad_all(v, 0, 0);
    lv_obj_remove_flag(v, LV_OBJ_FLAG_SCROLLABLE);
    return v;
}

void scr_clock_create(lv_obj_t *scr) {
    watch_cfg_t cfg;
    net_cfg_get(&cfg);
    s_alm_hr  = cfg.alarm_hr;
    s_alm_min = cfg.alarm_min;
    s_alm_en  = cfg.alarm_en;

    watch_create_header(scr, LV_SYMBOL_LEFT " Apps", on_back, "Clock", NULL, NULL);

    lv_obj_t *bar = lv_obj_create(scr);
    lv_obj_set_size(bar, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 48);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 68);
    lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    static const char *names[3] = { "Alarm", "Stop", "Timer" };
    for (int i = 0; i < 3; i++) {
        lv_obj_t *b = lv_button_create(bar);
        lv_obj_set_size(b, 112, 44);
        lv_obj_set_style_bg_color(b, lv_color_hex(COL_CARD2), 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(b, 0, 0);
        lv_obj_set_style_radius(b, 22, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_add_event_cb(b, on_tab_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, names[i]);
        lv_obj_set_style_text_color(l, lv_color_hex(COL_TEXT), 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
        lv_obj_center(l);
        s_tab_btns[i] = b;
    }

    /* === TAB 0: EDITABLE ALARM === */
    s_views[TAB_ALARM] = make_tab_view(scr);

    lv_obj_t *acard = lv_obj_create(s_views[TAB_ALARM]);
    lv_obj_set_size(acard, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 206);
    lv_obj_align(acard, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_set_style_bg_color(acard, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(acard, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(acard, 0, 0);
    lv_obj_set_style_radius(acard, 24, 0);
    lv_obj_set_style_pad_all(acard, 16, 0);
    lv_obj_remove_flag(acard, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *b_hp = watch_create_pill_btn(acard, "+", COL_CARD2, 86, 46, NULL);
    lv_obj_align(b_hp, LV_ALIGN_TOP_LEFT, 24, 0);
    lv_obj_add_event_cb(b_hp, on_alm_adj, LV_EVENT_CLICKED, (void *)(intptr_t)1);

    lv_obj_t *b_mp = watch_create_pill_btn(acard, "+", COL_CARD2, 86, 46, NULL);
    lv_obj_align(b_mp, LV_ALIGN_TOP_RIGHT, -24, 0);
    lv_obj_add_event_cb(b_mp, on_alm_adj, LV_EVENT_CLICKED, (void *)(intptr_t)3);

    s_lbl_alm = lv_label_create(acard);
    lv_obj_set_style_text_color(s_lbl_alm, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_lbl_alm, &lv_font_montserrat_48, 0);
    lv_obj_align(s_lbl_alm, LV_ALIGN_CENTER, 0, -4);
    refresh_alarm_label();

    lv_obj_t *b_hm = watch_create_pill_btn(acard, "-", COL_CARD2, 86, 46, NULL);
    lv_obj_align(b_hm, LV_ALIGN_BOTTOM_LEFT, 24, 0);
    lv_obj_add_event_cb(b_hm, on_alm_adj, LV_EVENT_CLICKED, (void *)(intptr_t)2);

    lv_obj_t *b_mm = watch_create_pill_btn(acard, "-", COL_CARD2, 86, 46, NULL);
    lv_obj_align(b_mm, LV_ALIGN_BOTTOM_RIGHT, -24, 0);
    lv_obj_add_event_cb(b_mm, on_alm_adj, LV_EVENT_CLICKED, (void *)(intptr_t)4);

    /* Enable row */
    lv_obj_t *erow = lv_obj_create(s_views[TAB_ALARM]);
    lv_obj_set_size(erow, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 62);
    lv_obj_align(erow, LV_ALIGN_TOP_MID, 0, 232);
    lv_obj_set_style_bg_color(erow, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(erow, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(erow, 0, 0);
    lv_obj_set_style_radius(erow, 20, 0);
    lv_obj_set_style_pad_hor(erow, 20, 0);
    lv_obj_remove_flag(erow, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *le = lv_label_create(erow);
    lv_label_set_text(le, "Enable Alarm");
    lv_obj_set_style_text_color(le, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(le, &lv_font_montserrat_16, 0);
    lv_obj_align(le, LV_ALIGN_LEFT_MID, 0, 0);

    s_sw_alm = lv_switch_create(erow);
    lv_obj_set_size(s_sw_alm, 58, 32);
    lv_obj_align(s_sw_alm, LV_ALIGN_RIGHT_MID, 0, 0);
    if (s_alm_en) lv_obj_add_state(s_sw_alm, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(s_sw_alm, lv_color_hex(COL_ORANGE), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_add_event_cb(s_sw_alm, on_alm_sw, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *btn_wake = watch_create_pill_btn(s_views[TAB_ALARM], "Test", COL_ORANGE,
                                               WATCH_DISP_W - (WATCH_SAFE_BTN_X * 2), 52, on_test_wake);
    lv_obj_align(btn_wake, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);

    /* === TAB 1: STOPWATCH === */
    s_views[TAB_STOP] = make_tab_view(scr);
    s_lbl_sw = lv_label_create(s_views[TAB_STOP]);
    lv_obj_set_style_text_color(s_lbl_sw, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_lbl_sw, &lv_font_montserrat_48, 0);
    lv_obj_align(s_lbl_sw, LV_ALIGN_TOP_MID, 0, 18);
    update_sw_label();

    s_lap_list = lv_obj_create(s_views[TAB_STOP]);
    lv_obj_set_size(s_lap_list, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 160);
    lv_obj_align(s_lap_list, LV_ALIGN_TOP_MID, 0, 92);
    lv_obj_set_style_bg_color(s_lap_list, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(s_lap_list, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_lap_list, 0, 0);
    lv_obj_set_style_radius(s_lap_list, 20, 0);
    lv_obj_set_style_pad_all(s_lap_list, 14, 0);
    lv_obj_set_style_pad_row(s_lap_list, 8, 0);
    lv_obj_set_flex_flow(s_lap_list, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *btn_lap = watch_create_pill_btn(s_views[TAB_STOP], "Lap / Reset", COL_CARD2,
                                              148, 52, on_sw_lap_reset);
    lv_obj_align(btn_lap, LV_ALIGN_BOTTOM_LEFT, WATCH_SAFE_BTN_X, -WATCH_SAFE_BOTTOM);

    s_btn_sw_start = watch_create_pill_btn(s_views[TAB_STOP], s_sw_running ? "Stop" : "Start",
                                           s_sw_running ? COL_RED : COL_GREEN, 148, 52, on_sw_start_stop);
    lv_obj_align(s_btn_sw_start, LV_ALIGN_BOTTOM_RIGHT, -WATCH_SAFE_BTN_X, -WATCH_SAFE_BOTTOM);
    s_lbl_sw_start = lv_obj_get_child(s_btn_sw_start, 0);

    /* === TAB 2: TIMER + PRESETS === */
    s_views[TAB_TIMER] = make_tab_view(scr);

    s_arc_tmr = lv_arc_create(s_views[TAB_TIMER]);
    lv_obj_set_size(s_arc_tmr, 184, 184);
    lv_obj_align(s_arc_tmr, LV_ALIGN_TOP_MID, 0, 10);
    lv_arc_set_bg_angles(s_arc_tmr, 0, 360);
    lv_arc_set_rotation(s_arc_tmr, 270);
    lv_obj_remove_style(s_arc_tmr, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(s_arc_tmr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_color(s_arc_tmr, lv_color_hex(COL_CARD2), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_arc_tmr, lv_color_hex(COL_CYAN), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(s_arc_tmr, 12, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arc_tmr, 12, LV_PART_INDICATOR);

    s_lbl_tmr = lv_label_create(s_arc_tmr);
    lv_obj_set_style_text_color(s_lbl_tmr, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_lbl_tmr, &lv_font_montserrat_32, 0);
    lv_obj_center(s_lbl_tmr);
    update_tmr_ui();

    /* Preset pills: 1m, 3m, 5m, 10m, 15m, 30m */
    lv_obj_t *prow = lv_obj_create(s_views[TAB_TIMER]);
    lv_obj_set_size(prow, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 96);
    lv_obj_align(prow, LV_ALIGN_TOP_MID, 0, 200);
    lv_obj_set_style_bg_opa(prow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(prow, 0, 0);
    lv_obj_set_style_pad_all(prow, 0, 0);
    lv_obj_set_style_pad_row(prow, 8, 0);
    lv_obj_set_style_pad_column(prow, 8, 0);
    lv_obj_set_flex_flow(prow, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(prow, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(prow, LV_OBJ_FLAG_SCROLLABLE);

    static const int pmins[6] = { 1, 3, 5, 10, 15, 30 };
    for (int i = 0; i < 6; i++) {
        char pl[8];
        snprintf(pl, sizeof(pl), "%dm", pmins[i]);
        lv_obj_t *pb = watch_create_pill_btn(prow, pl, COL_CARD2, 108, 44, NULL);
        lv_obj_add_event_cb(pb, on_tmr_preset, LV_EVENT_CLICKED, (void *)(intptr_t)pmins[i]);
    }

    lv_obj_t *btn_trst = watch_create_pill_btn(s_views[TAB_TIMER], "Reset", COL_CARD2,
                                               148, 52, on_tmr_reset);
    lv_obj_align(btn_trst, LV_ALIGN_BOTTOM_LEFT, WATCH_SAFE_BTN_X, -WATCH_SAFE_BOTTOM);

    s_btn_tmr_start = watch_create_pill_btn(s_views[TAB_TIMER], s_tmr_running ? "Pause" : "Start",
                                            s_tmr_running ? COL_AMBER : COL_GREEN, 148, 52, on_tmr_start_pause);
    lv_obj_align(s_btn_tmr_start, LV_ALIGN_BOTTOM_RIGHT, -WATCH_SAFE_BTN_X, -WATCH_SAFE_BOTTOM);
    s_lbl_tmr_start = lv_obj_get_child(s_btn_tmr_start, 0);

    s_alm_chk = lv_timer_create(alm_check_cb, 1000, NULL);
    if (s_sw_running)  s_sw_timer  = lv_timer_create(sw_timer_cb, 50, NULL);
    if (s_tmr_running) s_tmr_timer = lv_timer_create(tmr_timer_cb, 1000, NULL);

    show_tab(s_tab);
}

void scr_clock_on_pause(void) {
    save_alarm_nvs();
}

void scr_clock_destroy(void) {
    stop_timers();
    s_wake_overlay = NULL;
    s_lbl_alm = s_sw_alm = NULL;
    s_lbl_sw = s_lbl_sw_start = s_btn_sw_start = s_lap_list = NULL;
    s_arc_tmr = s_lbl_tmr = s_lbl_tmr_start = s_btn_tmr_start = NULL;
    for (int i = 0; i < 3; i++) {
        s_tab_btns[i] = NULL;
        s_views[i] = NULL;
    }
}
