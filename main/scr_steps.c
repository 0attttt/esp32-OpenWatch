#include "ui_router.h"
#include "hw_board.h"
#include "watch_theme.h"

#include <stdio.h>

static const uint32_t s_goal_presets[6] = { 1000, 3000, 5000, 8000, 10000, 12000 };

static int         s_page          = 0;
static lv_timer_t *s_timer         = NULL;
static lv_obj_t   *s_views[3]      = { NULL, NULL, NULL };
static lv_obj_t   *s_tab_btns[3]   = { NULL, NULL, NULL };

/* Page 0: Today */
static lv_obj_t   *s_arc           = NULL;
static lv_obj_t   *s_lbl_steps     = NULL;
static lv_obj_t   *s_lbl_goal_sub  = NULL;
static lv_obj_t   *s_lbl_pct       = NULL;
static lv_obj_t   *s_lbl_goal_val  = NULL;

/* Page 1: Hourly */
static lv_obj_t          *s_lbl_hr_total = NULL;
static lv_obj_t          *s_lbl_hr_peak  = NULL;
static lv_obj_t          *s_chart_hr     = NULL;
static lv_chart_series_t *s_ser_hr       = NULL;

/* Page 2: 7 Days */
static lv_obj_t          *s_lbl_7d_avg   = NULL;
static lv_obj_t          *s_chart_7d     = NULL;
static lv_chart_series_t *s_ser_7d       = NULL;
static uint32_t           s_hist_cache[7];

static void format_comma(char *out, size_t sz, uint32_t val) {
    if (val >= 1000) {
        snprintf(out, sz, "%lu,%03lu",
                 (unsigned long)(val / 1000U),
                 (unsigned long)(val % 1000U));
    } else {
        snprintf(out, sz, "%lu", (unsigned long)val);
    }
}

static int find_goal_idx(uint32_t goal) {
    int best = 3;
    for (int i = 0; i < 6; i++) {
        if (s_goal_presets[i] == goal) return i;
        if (goal > s_goal_presets[i]) best = i;
    }
    return best;
}

static void chart_7d_draw_task_cb(lv_event_t *e) {
    lv_draw_task_t *draw_task = lv_event_get_draw_task(e);
    if (!draw_task) return;
    lv_draw_dsc_base_t *base_dsc = (lv_draw_dsc_base_t *)lv_draw_task_get_draw_dsc(draw_task);
    if (!base_dsc || base_dsc->part != LV_PART_ITEMS) return;

    lv_draw_fill_dsc_t *fill_dsc = lv_draw_task_get_fill_dsc(draw_task);
    if (!fill_dsc) return;

    uint32_t id = base_dsc->id2;
    if (id < 7) {
        uint32_t goal = hw_steps_get_goal();
        if (s_hist_cache[id] >= goal) {
            fill_dsc->color = lv_color_hex(COL_GREEN);
        } else if (id == 6) {
            fill_dsc->color = lv_color_hex(COL_CYAN);
        } else {
            fill_dsc->color = lv_color_hex(0x3A4254);
        }
    }
}

static void refresh_ui(void) {
    uint32_t steps = hw_imu_get_steps();
    uint32_t goal  = hw_steps_get_goal();
    if (goal < 1000) goal = 1000;
    int pct = hw_steps_get_pct();

    /* Page 0: Today */
    if (s_arc) {
        lv_arc_set_range(s_arc, 0, (int)goal);
        int val = (steps > goal) ? (int)goal : (int)steps;
        lv_arc_set_value(s_arc, val);
        lv_obj_set_style_arc_color(s_arc, lv_color_hex(pct >= 100 ? COL_GREEN : 0xFF2E63), LV_PART_INDICATOR);
    }
    if (s_lbl_steps) {
        char buf[24];
        format_comma(buf, sizeof(buf), steps);
        lv_label_set_text(s_lbl_steps, buf);
    }
    if (s_lbl_goal_sub) {
        char gb[16], buf[32];
        format_comma(gb, sizeof(gb), goal);
        snprintf(buf, sizeof(buf), "OF %s STEPS", gb);
        lv_label_set_text(s_lbl_goal_sub, buf);
    }
    if (s_lbl_pct) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d%%", pct);
        lv_label_set_text(s_lbl_pct, buf);
        lv_obj_set_style_text_color(s_lbl_pct, lv_color_hex(pct >= 100 ? COL_GREEN : COL_AMBER), 0);
    }
    if (s_lbl_goal_val) {
        char buf[16];
        format_comma(buf, sizeof(buf), goal);
        lv_label_set_text(s_lbl_goal_val, buf);
    }

    /* Page 1: Hourly */
    if (s_page == 1 && s_chart_hr && s_ser_hr) {
        uint16_t hr[24];
        hw_imu_get_hourly_steps(hr);
        uint16_t max_v = 100;
        int peak_h = 0;
        uint16_t peak_v = 0;
        for (int i = 0; i < 24; i++) {
            if (hr[i] > max_v) max_v = hr[i];
            if (hr[i] > peak_v) {
                peak_v = hr[i];
                peak_h = i;
            }
            lv_chart_set_value_by_id(s_chart_hr, s_ser_hr, (uint32_t)i, (int32_t)hr[i]);
        }
        lv_chart_set_range(s_chart_hr, LV_CHART_AXIS_PRIMARY_Y, 0, (int32_t)max_v);
        lv_chart_refresh(s_chart_hr);

        if (s_lbl_hr_total) {
            char buf[24];
            format_comma(buf, sizeof(buf), steps);
            lv_label_set_text(s_lbl_hr_total, buf);
        }
        if (s_lbl_hr_peak) {
            char buf[40];
            if (peak_v > 0) {
                snprintf(buf, sizeof(buf), "Peak Hour: %02d:00 · Reset 00:00", peak_h);
            } else {
                snprintf(buf, sizeof(buf), "No activity yet · Reset 00:00");
            }
            lv_label_set_text(s_lbl_hr_peak, buf);
        }
    }

    /* Page 2: 7 Days */
    if (s_page == 2 && s_chart_7d && s_ser_7d) {
        hw_steps_get_history_7d(s_hist_cache);
        uint32_t max_v = goal;
        uint32_t sum = 0;
        for (int i = 0; i < 7; i++) {
            sum += s_hist_cache[i];
            if (s_hist_cache[i] > max_v) max_v = s_hist_cache[i];
            lv_chart_set_value_by_id(s_chart_7d, s_ser_7d, (uint32_t)i, (int32_t)s_hist_cache[i]);
        }
        if (max_v < 1000) max_v = 1000;
        lv_chart_set_range(s_chart_7d, LV_CHART_AXIS_PRIMARY_Y, 0, (int32_t)max_v);
        lv_chart_refresh(s_chart_7d);

        if (s_lbl_7d_avg) {
            char buf[24];
            format_comma(buf, sizeof(buf), sum / 7U);
            lv_label_set_text(s_lbl_7d_avg, buf);
        }
    }
}

static void show_page(int p) {
    if (p < 0 || p > 2) p = 0;
    s_page = p;
    for (int i = 0; i < 3; i++) {
        if (s_views[i]) {
            if (i == s_page) lv_obj_remove_flag(s_views[i], LV_OBJ_FLAG_HIDDEN);
            else             lv_obj_add_flag(s_views[i], LV_OBJ_FLAG_HIDDEN);
        }
        if (s_tab_btns[i]) {
            lv_obj_set_style_bg_color(
                s_tab_btns[i],
                lv_color_hex(i == s_page ? COL_GREEN : COL_CARD2),
                0
            );
        }
    }
    refresh_ui();
}

static void on_tab_click(lv_event_t *e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    hw_motor_pulse(10);
    show_page(idx);
}

static void on_goal_step(lv_event_t *e) {
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    int idx = find_goal_idx(hw_steps_get_goal()) + delta;
    if (idx < 0) idx = 0;
    if (idx > 5) idx = 5;
    hw_steps_set_goal(s_goal_presets[idx]);
    hw_steps_save_sd();
    hw_motor_pulse(12);
    refresh_ui();
}

static void on_back(lv_event_t *e) {
    (void)e;
    hw_steps_save_sd();
    ui_go_back();
}

static void on_add_demo(lv_event_t *e) {
    (void)e;
    hw_imu_add_steps(200);
    hw_motor_pulse(15);
    hw_steps_save_sd();
    refresh_ui();
}

static void on_reset(lv_event_t *e) {
    (void)e;
    hw_imu_reset_steps();
    hw_motor_pulse(25);
    hw_steps_save_sd();
    refresh_ui();
}

static void timer_cb(lv_timer_t *t) {
    (void)t;
    refresh_ui();
}

void scr_steps_create(lv_obj_t *scr) {
    watch_create_header(scr, LV_SYMBOL_LEFT " Apps", on_back, "Steps", NULL, NULL);

    /* Top Tabs: Today | Hourly | 7 Days */
    lv_obj_t *bar = lv_obj_create(scr);
    lv_obj_set_size(bar, 348, 46);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 68);
    lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    static const char *tnames[3] = { "Today", "Hourly", "7 Days" };
    for (int i = 0; i < 3; i++) {
        lv_obj_t *b = lv_button_create(bar);
        lv_obj_set_size(b, 110, 44);
        lv_obj_set_style_bg_color(b, lv_color_hex(COL_CARD2), 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(b, 0, 0);
        lv_obj_set_style_radius(b, 22, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_add_event_cb(b, on_tab_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, tnames[i]);
        lv_obj_set_style_text_color(l, lv_color_hex(COL_TEXT), 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
        lv_obj_center(l);
        s_tab_btns[i] = b;
    }

    /* === Page 0: Today Ring + Goal Selector + Actions === */
    s_views[0] = lv_obj_create(scr);
    lv_obj_set_size(s_views[0], WATCH_DISP_W, WATCH_DISP_H - 120);
    lv_obj_align(s_views[0], LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(s_views[0], LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_views[0], 0, 0);
    lv_obj_set_style_pad_all(s_views[0], 0, 0);
    lv_obj_remove_flag(s_views[0], LV_OBJ_FLAG_SCROLLABLE);

    s_arc = lv_arc_create(s_views[0]);
    lv_obj_set_size(s_arc, 188, 188);
    lv_obj_align(s_arc, LV_ALIGN_TOP_MID, 0, 6);
    lv_arc_set_range(s_arc, 0, (int)hw_steps_get_goal());
    lv_arc_set_bg_angles(s_arc, 0, 360);
    lv_arc_set_rotation(s_arc, 270);
    lv_obj_remove_style(s_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(s_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(0x1D212B), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(0xFF2E63), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(s_arc, 14, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arc, 14, LV_PART_INDICATOR);

    s_lbl_steps = lv_label_create(s_arc);
    lv_label_set_text(s_lbl_steps, "0");
    lv_obj_set_style_text_color(s_lbl_steps, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_lbl_steps, &lv_font_montserrat_32, 0);
    lv_obj_align(s_lbl_steps, LV_ALIGN_CENTER, 0, -18);

    s_lbl_goal_sub = lv_label_create(s_arc);
    lv_label_set_text(s_lbl_goal_sub, "OF 8,000 STEPS");
    lv_obj_set_style_text_color(s_lbl_goal_sub, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(s_lbl_goal_sub, &lv_font_montserrat_14, 0);
    lv_obj_align(s_lbl_goal_sub, LV_ALIGN_CENTER, 0, 12);

    s_lbl_pct = lv_label_create(s_arc);
    lv_label_set_text(s_lbl_pct, "0%");
    lv_obj_set_style_text_color(s_lbl_pct, lv_color_hex(COL_AMBER), 0);
    lv_obj_set_style_text_font(s_lbl_pct, &lv_font_montserrat_16, 0);
    lv_obj_align(s_lbl_pct, LV_ALIGN_CENTER, 0, 34);

    /* Daily Goal Selector Card */
    lv_obj_t *goal_row = lv_obj_create(s_views[0]);
    lv_obj_set_size(goal_row, 330, 58);
    lv_obj_align(goal_row, LV_ALIGN_TOP_MID, 0, 206);
    lv_obj_set_style_bg_color(goal_row, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(goal_row, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(goal_row, 0, 0);
    lv_obj_set_style_radius(goal_row, 20, 0);
    lv_obj_set_style_pad_hor(goal_row, 10, 0);
    lv_obj_set_style_pad_ver(goal_row, 0, 0);
    lv_obj_remove_flag(goal_row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *btn_gm = watch_create_pill_btn(goal_row, LV_SYMBOL_MINUS, COL_CARD2, 46, 46, NULL);
    lv_obj_align(btn_gm, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_add_event_cb(btn_gm, on_goal_step, LV_EVENT_CLICKED, (void *)(intptr_t)(-1));

    lv_obj_t *lbl_gtitle = lv_label_create(goal_row);
    lv_label_set_text(lbl_gtitle, "DAILY GOAL");
    lv_obj_set_style_text_color(lbl_gtitle, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(lbl_gtitle, &lv_font_montserrat_14, 0);
    lv_obj_align(lbl_gtitle, LV_ALIGN_CENTER, 0, -10);

    s_lbl_goal_val = lv_label_create(goal_row);
    lv_label_set_text(s_lbl_goal_val, "8,000");
    lv_obj_set_style_text_color(s_lbl_goal_val, lv_color_hex(COL_AMBER), 0);
    lv_obj_set_style_text_font(s_lbl_goal_val, &lv_font_montserrat_20, 0);
    lv_obj_align(s_lbl_goal_val, LV_ALIGN_CENTER, 0, 10);

    lv_obj_t *btn_gp = watch_create_pill_btn(goal_row, LV_SYMBOL_PLUS, COL_CARD2, 46, 46, NULL);
    lv_obj_align(btn_gp, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(btn_gp, on_goal_step, LV_EVENT_CLICKED, (void *)(intptr_t)1);

    /* Action Buttons: Reset 0 | +200 Demo */
    lv_obj_t *btn_rst = watch_create_pill_btn(s_views[0], "Reset 0", COL_CARD2, 148, 46, on_reset);
    lv_obj_align(btn_rst, LV_ALIGN_BOTTOM_LEFT, WATCH_SAFE_BTN_X, -WATCH_SAFE_BOTTOM);

    lv_obj_t *btn_add = watch_create_pill_btn(s_views[0], "+200 Demo", COL_ORANGE, 148, 46, on_add_demo);
    lv_obj_align(btn_add, LV_ALIGN_BOTTOM_RIGHT, -WATCH_SAFE_BTN_X, -WATCH_SAFE_BOTTOM);

    /* === Page 1: Hourly Bar Chart === */
    s_views[1] = lv_obj_create(scr);
    lv_obj_set_size(s_views[1], WATCH_DISP_W, WATCH_DISP_H - 120);
    lv_obj_align(s_views[1], LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(s_views[1], LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_views[1], 0, 0);
    lv_obj_set_style_pad_all(s_views[1], 0, 0);
    lv_obj_remove_flag(s_views[1], LV_OBJ_FLAG_SCROLLABLE);

    s_lbl_hr_total = lv_label_create(s_views[1]);
    lv_label_set_text(s_lbl_hr_total, "0");
    lv_obj_set_style_text_color(s_lbl_hr_total, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_lbl_hr_total, &lv_font_montserrat_32, 0);
    lv_obj_align(s_lbl_hr_total, LV_ALIGN_TOP_MID, 0, 6);

    s_lbl_hr_peak = lv_label_create(s_views[1]);
    lv_label_set_text(s_lbl_hr_peak, "Peak Hour · Reset 00:00");
    lv_obj_set_style_text_color(s_lbl_hr_peak, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(s_lbl_hr_peak, &lv_font_montserrat_14, 0);
    lv_obj_align(s_lbl_hr_peak, LV_ALIGN_TOP_MID, 0, 44);

    s_chart_hr = lv_chart_create(s_views[1]);
    lv_obj_set_size(s_chart_hr, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 232);
    lv_obj_align(s_chart_hr, LV_ALIGN_TOP_MID, 0, 72);
    lv_chart_set_type(s_chart_hr, LV_CHART_TYPE_BAR);
    lv_chart_set_point_count(s_chart_hr, 24);
    lv_chart_set_range(s_chart_hr, LV_CHART_AXIS_PRIMARY_Y, 0, 1000);
    lv_obj_set_style_bg_color(s_chart_hr, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(s_chart_hr, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_chart_hr, 0, 0);
    lv_obj_set_style_radius(s_chart_hr, 20, 0);
    lv_obj_set_style_pad_all(s_chart_hr, 12, 0);
    s_ser_hr = lv_chart_add_series(s_chart_hr, lv_color_hex(0xFF2E63), LV_CHART_AXIS_PRIMARY_Y);

    lv_obj_t *lbl_hx = lv_label_create(s_views[1]);
    lv_label_set_text(lbl_hx, "00h          08h          16h          23h");
    lv_obj_set_style_text_color(lbl_hx, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(lbl_hx, &lv_font_montserrat_14, 0);
    lv_obj_align(lbl_hx, LV_ALIGN_TOP_MID, 0, 314);

    /* === Page 2: 7-Day History Bar Chart (SD) === */
    s_views[2] = lv_obj_create(scr);
    lv_obj_set_size(s_views[2], WATCH_DISP_W, WATCH_DISP_H - 120);
    lv_obj_align(s_views[2], LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(s_views[2], LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_views[2], 0, 0);
    lv_obj_set_style_pad_all(s_views[2], 0, 0);
    lv_obj_remove_flag(s_views[2], LV_OBJ_FLAG_SCROLLABLE);

    s_lbl_7d_avg = lv_label_create(s_views[2]);
    lv_label_set_text(s_lbl_7d_avg, "0");
    lv_obj_set_style_text_color(s_lbl_7d_avg, lv_color_hex(COL_GREEN), 0);
    lv_obj_set_style_text_font(s_lbl_7d_avg, &lv_font_montserrat_32, 0);
    lv_obj_align(s_lbl_7d_avg, LV_ALIGN_TOP_MID, 0, 6);

    lv_obj_t *lbl_7d_sub = lv_label_create(s_views[2]);
    lv_label_set_text(lbl_7d_sub, "7-Day Daily Avg · Green = Goal");
    lv_obj_set_style_text_color(lbl_7d_sub, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(lbl_7d_sub, &lv_font_montserrat_14, 0);
    lv_obj_align(lbl_7d_sub, LV_ALIGN_TOP_MID, 0, 44);

    s_chart_7d = lv_chart_create(s_views[2]);
    lv_obj_set_size(s_chart_7d, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 232);
    lv_obj_align(s_chart_7d, LV_ALIGN_TOP_MID, 0, 72);
    lv_chart_set_type(s_chart_7d, LV_CHART_TYPE_BAR);
    lv_chart_set_point_count(s_chart_7d, 7);
    lv_chart_set_range(s_chart_7d, LV_CHART_AXIS_PRIMARY_Y, 0, 8000);
    lv_obj_set_style_bg_color(s_chart_7d, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(s_chart_7d, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_chart_7d, 0, 0);
    lv_obj_set_style_radius(s_chart_7d, 20, 0);
    lv_obj_set_style_pad_all(s_chart_7d, 14, 0);
    lv_obj_add_flag(s_chart_7d, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
    lv_obj_add_event_cb(s_chart_7d, chart_7d_draw_task_cb, LV_EVENT_DRAW_TASK_ADDED, NULL);
    s_ser_7d = lv_chart_add_series(s_chart_7d, lv_color_hex(0x3A4254), LV_CHART_AXIS_PRIMARY_Y);

    lv_obj_t *lbl_7x = lv_label_create(s_views[2]);
    lv_label_set_text(lbl_7x, "-6d     -5d     -4d     -3d     -2d     -1d     Now");
    lv_obj_set_style_text_color(lbl_7x, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(lbl_7x, &lv_font_montserrat_14, 0);
    lv_obj_align(lbl_7x, LV_ALIGN_TOP_MID, 0, 314);

    show_page(s_page);
    s_timer = lv_timer_create(timer_cb, 1000, NULL);
}

void scr_steps_on_pause(void) {
    hw_steps_save_sd();
}

void scr_steps_destroy(void) {
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    hw_steps_save_sd();
    for (int i = 0; i < 3; i++) {
        s_views[i] = NULL;
        s_tab_btns[i] = NULL;
    }
    s_arc = NULL;
    s_lbl_steps = s_lbl_goal_sub = s_lbl_pct = s_lbl_goal_val = NULL;
    s_lbl_hr_total = s_lbl_hr_peak = NULL;
    s_chart_hr = NULL;
    s_ser_hr = NULL;
    s_lbl_7d_avg = NULL;
    s_chart_7d = NULL;
    s_ser_7d = NULL;
}
