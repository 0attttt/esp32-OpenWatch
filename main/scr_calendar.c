#include "ui_router.h"
#include "hw_board.h"
#include "watch_theme.h"

#include <stdio.h>

#define CAL_MIN_YEAR 1970
#define CAL_MAX_YEAR 2099

static int s_view_year  = 2026;
static int s_view_month = 12; /* 1..12 */
static int s_today_y    = 2026;
static int s_today_m    = 12;
static int s_today_d    = 27;

static lv_obj_t *s_lbl_ym    = NULL;
static lv_obj_t *s_grid      = NULL;
static lv_obj_t *s_btn_today = NULL;
static lv_obj_t *s_lbl_today = NULL;

static const char *s_months[12] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
};

static const char *s_months_short[12] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};

static bool is_leap(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static int days_in_month(int y, int m) {
    static const int d[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    if (m == 2 && is_leap(y)) return 29;
    return d[(m - 1) % 12];
}

/* Returns 0=Sun .. 6=Sat using Sakamoto's algorithm */
static int first_weekday_sun0(int y, int m) {
    static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    int yy = (m < 3) ? (y - 1) : y;
    return (yy + yy / 4 - yy / 100 + yy / 400 + t[m - 1] + 1) % 7;
}

static void render_month(void) {
    if (!s_lbl_ym || !s_grid) return;

    char buf[32];
    snprintf(buf, sizeof(buf), "%s %d", s_months[(s_view_month - 1) % 12], s_view_year);
    lv_label_set_text(s_lbl_ym, buf);

    lv_obj_clean(s_grid);

    int start_col = first_weekday_sun0(s_view_year, s_view_month);
    int dim = days_in_month(s_view_year, s_view_month);

    for (int cell = 0; cell < 42; cell++) {
        lv_obj_t *box = lv_obj_create(s_grid);
        lv_obj_set_size(box, 46, 39);
        lv_obj_set_style_border_width(box, 0, 0);
        lv_obj_set_style_radius(box, 12, 0);
        lv_obj_set_style_pad_all(box, 0, 0);
        lv_obj_set_style_shadow_width(box, 0, 0);
        lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);

        int day = cell - start_col + 1;
        if (day >= 1 && day <= dim) {
            int col = cell % 7;
            bool is_weekend = (col == 0 || col == 6);
            bool is_today = (s_view_year == s_today_y &&
                             s_view_month == s_today_m &&
                             day == s_today_d);

            lv_obj_set_style_bg_color(box, lv_color_hex(is_today ? 0xFF5A26 : COL_CARD), 0);
            lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);

            char db[16];
            snprintf(db, sizeof(db), "%d", day);
            lv_obj_t *l = lv_label_create(box);
            lv_label_set_text(l, db);
            lv_obj_set_style_text_color(
                l,
                lv_color_hex(is_today ? 0xFFFFFF : (is_weekend ? 0xFF8C66 : 0xE6EBF2)),
                0
            );
            lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
            lv_obj_center(l);
        } else {
            lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
        }
    }

    if (s_btn_today && s_lbl_today) {
        bool is_current = (s_view_year == s_today_y && s_view_month == s_today_m);
        if (is_current) {
            char tb[24];
            snprintf(tb, sizeof(tb), "Today · %s %d",
                     s_months_short[(s_today_m - 1) % 12], s_today_d);
            lv_label_set_text(s_lbl_today, tb);
            lv_obj_set_style_bg_color(s_btn_today, lv_color_hex(0x202634), 0);
            lv_obj_set_style_text_color(s_lbl_today, lv_color_hex(COL_CYAN), 0);
        } else {
            lv_label_set_text(s_lbl_today, LV_SYMBOL_REFRESH " Back to Today");
            lv_obj_set_style_bg_color(s_btn_today, lv_color_hex(COL_CYAN), 0);
            lv_obj_set_style_text_color(s_lbl_today, lv_color_hex(0x000000), 0);
        }
    }
}

static void on_prev_m(lv_event_t *e) {
    (void)e;
    if (s_view_year == CAL_MIN_YEAR && s_view_month == 1) return;
    s_view_month--;
    if (s_view_month < 1) {
        s_view_month = 12;
        s_view_year--;
    }
    hw_motor_pulse(12);
    render_month();
}

static void on_next_m(lv_event_t *e) {
    (void)e;
    if (s_view_year == CAL_MAX_YEAR && s_view_month == 12) return;
    s_view_month++;
    if (s_view_month > 12) {
        s_view_month = 1;
        s_view_year++;
    }
    hw_motor_pulse(12);
    render_month();
}

static void on_go_today(lv_event_t *e) {
    (void)e;
    s_view_year  = s_today_y;
    s_view_month = s_today_m;
    hw_motor_pulse(14);
    render_month();
}

static void on_back(lv_event_t *e) {
    (void)e;
    ui_go_back();
}

void scr_calendar_create(lv_obj_t *scr) {
    hw_time_t now;
    hw_rtc_get(&now);
    s_today_y = (now.year >= CAL_MIN_YEAR && now.year <= CAL_MAX_YEAR) ? now.year : 2026;
    s_today_m = (now.month >= 1 && now.month <= 12) ? now.month : 1;
    s_today_d = (now.day >= 1 && now.day <= 31) ? now.day : 1;
    s_view_year  = s_today_y;
    s_view_month = s_today_m;

    watch_create_header(scr, LV_SYMBOL_LEFT " Apps", on_back, "Calendar", NULL, NULL);

    /* Month switcher row */
    lv_obj_t *nav = lv_obj_create(scr);
    lv_obj_set_size(nav, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 48);
    lv_obj_align(nav, LV_ALIGN_TOP_MID, 0, 68);
    lv_obj_set_style_bg_opa(nav, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(nav, 0, 0);
    lv_obj_set_style_pad_all(nav, 0, 0);
    lv_obj_remove_flag(nav, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *bprev = watch_create_pill_btn(nav, LV_SYMBOL_LEFT, COL_CARD2, 48, 44, on_prev_m);
    lv_obj_align(bprev, LV_ALIGN_LEFT_MID, 0, 0);

    s_lbl_ym = lv_label_create(nav);
    lv_obj_set_style_text_color(s_lbl_ym, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_lbl_ym, &lv_font_montserrat_20, 0);
    lv_obj_align(s_lbl_ym, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *bnext = watch_create_pill_btn(nav, LV_SYMBOL_RIGHT, COL_CARD2, 48, 44, on_next_m);
    lv_obj_align(bnext, LV_ALIGN_RIGHT_MID, 0, 0);

    /* Weekday header: Sunday-first (S M T W T F S), Sun & Sat in #FF5A26 */
    lv_obj_t *wrow = lv_obj_create(scr);
    lv_obj_set_size(wrow, 352, 24);
    lv_obj_align(wrow, LV_ALIGN_TOP_MID, 0, 122);
    lv_obj_set_style_bg_opa(wrow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(wrow, 0, 0);
    lv_obj_set_style_pad_all(wrow, 0, 0);
    lv_obj_set_flex_flow(wrow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wrow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(wrow, LV_OBJ_FLAG_SCROLLABLE);

    static const char *wd[7] = { "S", "M", "T", "W", "T", "F", "S" };
    for (int i = 0; i < 7; i++) {
        lv_obj_t *l = lv_label_create(wrow);
        lv_label_set_text(l, wd[i]);
        lv_obj_set_width(l, 46);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_color(l, lv_color_hex((i == 0 || i == 6) ? 0xFF5A26 : COL_SUB), 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
    }

    /* 7x6 day grid */
    s_grid = lv_obj_create(scr);
    lv_obj_set_size(s_grid, 352, 260);
    lv_obj_align(s_grid, LV_ALIGN_TOP_MID, 0, 150);
    lv_obj_set_style_bg_opa(s_grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_grid, 0, 0);
    lv_obj_set_style_pad_all(s_grid, 0, 0);
    lv_obj_set_style_pad_row(s_grid, 4, 0);
    lv_obj_set_style_pad_column(s_grid, 5, 0);
    lv_obj_set_flex_flow(s_grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_remove_flag(s_grid, LV_OBJ_FLAG_SCROLLABLE);

    /* Bottom safe-zone Today jump button */
    s_btn_today = lv_button_create(scr);
    lv_obj_set_size(s_btn_today, LV_SIZE_CONTENT, 44);
    lv_obj_set_style_min_width(s_btn_today, 156, 0);
    lv_obj_set_style_bg_color(s_btn_today, lv_color_hex(0x202634), 0);
    lv_obj_set_style_bg_opa(s_btn_today, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_btn_today, 0, 0);
    lv_obj_set_style_radius(s_btn_today, 22, 0);
    lv_obj_set_style_shadow_width(s_btn_today, 0, 0);
    lv_obj_set_style_pad_hor(s_btn_today, 22, 0);
    lv_obj_align(s_btn_today, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);
    lv_obj_add_event_cb(s_btn_today, on_go_today, LV_EVENT_CLICKED, NULL);

    s_lbl_today = lv_label_create(s_btn_today);
    lv_obj_set_style_text_font(s_lbl_today, &lv_font_montserrat_16, 0);
    lv_obj_center(s_lbl_today);

    render_month();
}

void scr_calendar_destroy(void) {
    s_lbl_ym    = NULL;
    s_grid      = NULL;
    s_btn_today = NULL;
    s_lbl_today = NULL;
}
