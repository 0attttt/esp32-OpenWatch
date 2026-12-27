#include "ui_router.h"
#include "hw_board.h"
#include "net_config.h"
#include "watch_theme.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define WF_COUNT 12

/* Palette helpers matching watchfaces_gallery.html */
#define WF_COL_RED_ORANGE  0xFF4526
#define WF_COL_TYPO_ORANGE 0xE86332
#define WF_COL_SPLIT_ORG   0xFF5A26
#define WF_COL_TEAL        0x24E5B8
#define WF_COL_TEAL_PANEL  0x081E20
#define WF_COL_TEAL_BORDER 0x12464A
#define WF_COL_TEAL_TRACK  0x16373B
#define WF_COL_HUD_AMBER   0xE09132
#define WF_COL_HUD_LINE    0xC87D28
#define WF_COL_EMERALD     0x22C55E
#define WF_COL_EMERALD_HI  0x4ADE80
#define WF_COL_EMERALD_TXT 0x39D349
#define WF_COL_RIBBON_BG1  0x0D3B21
#define WF_COL_RIBBON_BG2  0x175933
#define WF_COL_RIBBON_DATE 0xC8F5D1
#define WF_COL_CHAMPAGNE   0xD2A884
#define WF_COL_CHAMP_SUB   0xC49B78
#define WF_COL_NIKE_PILL   0x1C1F26
#define WF_COL_GHOST       0x363C4A
#define WF_COL_DIM_GRAY    0x7D879B
#define WF_COL_SOFT_WHITE  0xD7DDE8

static const char *const s_wf_names[WF_COUNT] = {
    "Minimal Analog",
    "Typo Stack",
    "Nothing Matrix",
    "Editorial Roll",
    "Dual-Tone Split",
    "Cyan Teal Sport",
    "Aulumu Tactical",
    "Aulumu Tech HUD",
    "Emerald Analog",
    "Emerald Ribbon",
    "Champagne Serif",
    "Nike Bold Italic",
};

static const char *const s_wday_up[7] = {
    "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"
};
static const char *const s_wday_lo[7] = {
    "sun", "mon", "tue", "wed", "thu", "fri", "sat"
};
static const char *const s_wday_full_cap[7] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
};
static const char *const s_mon_up[12] = {
    "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
    "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
};
static const char *const s_mon_cap[12] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};
static const char *const s_mon_full_up[12] = {
    "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
    "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"
};
static const char *const s_mon_full_cap[12] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
};

/* 5x7 dot-matrix bitmap for Face 2 (Nothing Dot-Matrix) */
static const uint8_t s_dot_font[10][7] = {
    { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E }, /* 0 */
    { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E }, /* 1 */
    { 0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F }, /* 2 */
    { 0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E }, /* 3 */
    { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 }, /* 4 */
    { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E }, /* 5 */
    { 0x0E, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x0E }, /* 6 */
    { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 }, /* 7 */
    { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E }, /* 8 */
    { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x0E }, /* 9 */
};

/* 7-segment bitmask: bit0=a(top) bit1=b(tr) bit2=c(br) bit3=d(bot) bit4=e(bl) bit5=f(tl) bit6=g(mid) */
static const uint8_t s_seg_map[10] = {
    0x3F, /* 0 */
    0x06, /* 1 */
    0x5B, /* 2 */
    0x4F, /* 3 */
    0x66, /* 4 */
    0x6D, /* 5 */
    0x7D, /* 6 */
    0x07, /* 7 */
    0x7F, /* 8 */
    0x6F, /* 9 */
};

typedef struct {
    lv_obj_t *seg[7];
    uint8_t   last_val;
} seg_digit_t;

typedef struct {
    lv_obj_t *dots[35]; /* 5 cols x 7 rows */
    uint8_t   last_val;
} dot_digit_t;

/* Core state */
static int         s_wf_idx      = 0;
static bool        s_picker_mode = false;
static lv_timer_t *s_timer       = NULL;
static lv_obj_t   *s_root        = NULL;
static lv_obj_t   *s_faces[WF_COUNT];
static lv_obj_t   *s_lp_arc      = NULL;

/* Dirty-check cache */
static int      s_last_face     = -1;
static int      s_last_sec      = -1;
static int      s_last_min      = -1;
static int      s_last_hour     = -1;
static int      s_last_day      = -1;
static int      s_last_batt     = -1;
static uint32_t s_last_steps    = UINT32_MAX;
static bool     s_last_use24h   = true;
static bool     s_last_alarm_en = false;
static int      s_last_alarm_hr = -1;
static int      s_last_alarm_mn = -1;

/* Live Visual Watchface Picker overlays */
static lv_obj_t *s_picker_frame = NULL;
static lv_obj_t *s_picker_badge = NULL;
static lv_obj_t *s_picker_blbl  = NULL;
static lv_obj_t *s_picker_prev  = NULL;
static lv_obj_t *s_picker_next  = NULL;
static lv_obj_t *s_picker_apply = NULL;

/* Face 0: Minimal Analog */
static lv_obj_t           *s_f0_hr   = NULL;
static lv_obj_t           *s_f0_min  = NULL;
static lv_obj_t           *s_f0_sec  = NULL;
static lv_obj_t           *s_f0_date = NULL;
static lv_point_precise_t  s_f0_pts_hr[2];
static lv_point_precise_t  s_f0_pts_min[2];
static lv_point_precise_t  s_f0_pts_sec[2];

/* Face 1: Typo Stack */
static lv_obj_t *s_f1_wday = NULL;
static lv_obj_t *s_f1_day  = NULL;
static lv_obj_t *s_f1_time = NULL;
static lv_obj_t *s_f1_fmt  = NULL;

/* Face 2: Nothing Dot-Matrix */
static dot_digit_t s_f2_digits[4];
static lv_obj_t   *s_f2_batt_arc = NULL;
static lv_obj_t   *s_f2_batt_pct = NULL;
static lv_obj_t   *s_f2_batt_mv  = NULL;
static lv_obj_t   *s_f2_stp_arc  = NULL;
static lv_obj_t   *s_f2_stp_val  = NULL;
static lv_obj_t   *s_f2_wx_lbl   = NULL;

/* Face 3: Editorial Roll */
static lv_obj_t *s_f3_date = NULL;
static lv_obj_t *s_f3_prev = NULL;
static lv_obj_t *s_f3_time = NULL;
static lv_obj_t *s_f3_ampm = NULL;
static lv_obj_t *s_f3_next = NULL;
static lv_obj_t *s_f3_info = NULL;

/* Face 4: Dual-Tone Split */
static lv_obj_t *s_f4_day  = NULL;
static lv_obj_t *s_f4_mon  = NULL;
static lv_obj_t *s_f4_wday = NULL;
static lv_obj_t *s_f4_hh   = NULL;
static lv_obj_t *s_f4_mm   = NULL;
static lv_obj_t *s_f4_ampm = NULL;
static lv_obj_t *s_f4_stp  = NULL;
static lv_obj_t *s_f4_wx   = NULL;
static lv_obj_t *s_f4_wx_s = NULL;
static lv_obj_t *s_f4_batt = NULL;

/* Face 5: Cyan Teal Sport */
static lv_obj_t *s_f5_date     = NULL;
static lv_obj_t *s_f5_time     = NULL;
static lv_obj_t *s_f5_ampm     = NULL;
static lv_obj_t *s_f5_arc_stp  = NULL;
static lv_obj_t *s_f5_val_stp  = NULL;
static lv_obj_t *s_f5_arc_goal = NULL;
static lv_obj_t *s_f5_val_goal = NULL;
static lv_obj_t *s_f5_arc_kcal = NULL;
static lv_obj_t *s_f5_val_kcal = NULL;
static lv_obj_t *s_f5_batt_bar = NULL;
static lv_obj_t *s_f5_batt_lbl = NULL;

/* Face 6: Aulumu Tactical */
static seg_digit_t s_f6_digits[4];
static lv_obj_t   *s_f6_date     = NULL;
static lv_obj_t   *s_f6_stp_val  = NULL;
static lv_obj_t   *s_f6_stp_bar  = NULL;
static lv_obj_t   *s_f6_batt_val = NULL;
static lv_obj_t   *s_f6_wx_val   = NULL;
static lv_obj_t   *s_f6_wx_bar   = NULL;
static lv_obj_t   *s_f6_alm_val  = NULL;
static lv_obj_t   *s_f6_ampm     = NULL;

/* Face 7: Aulumu Tech HUD */
static seg_digit_t        s_f7_digits[4];
static lv_obj_t          *s_f7_date = NULL;
static lv_obj_t          *s_f7_sec  = NULL;
static lv_obj_t          *s_f7_batt = NULL;
static lv_obj_t          *s_f7_ampm = NULL;
static lv_point_precise_t s_f7_tri[4];
static lv_point_precise_t s_f7_tick_l[2];
static lv_point_precise_t s_f7_tick_r[2];
static lv_point_precise_t s_f7_poly_r[5];
static lv_point_precise_t s_f7_poly_bl[4];
static lv_point_precise_t s_f7_vbar[2];

/* Face 8: Emerald Stealth Analog */
static lv_obj_t           *s_f8_hr   = NULL;
static lv_obj_t           *s_f8_min  = NULL;
static lv_obj_t           *s_f8_sec  = NULL;
static lv_point_precise_t  s_f8_pts_hr[2];
static lv_point_precise_t  s_f8_pts_min[2];
static lv_point_precise_t  s_f8_pts_sec[2];

/* Face 9: Emerald Ribbon Minimal */
static seg_digit_t s_f9_digits[4];
static lv_obj_t   *s_f9_date = NULL;

/* Face 10: Champagne Serif Editorial */
static seg_digit_t s_f10_digits[4];
static lv_obj_t   *s_f10_date = NULL;

/* Face 11: Nike Bold Italic */
static seg_digit_t s_f11_digits[4];
static lv_obj_t   *s_f11_pill_lbl = NULL;

/* --- Common Helpers --- */

static lv_obj_t *make_face_root(lv_obj_t *parent) {
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_set_size(c, WATCH_DISP_W, WATCH_DISP_H);
    lv_obj_set_pos(c, 0, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(c, 0, 0);
    lv_obj_set_style_pad_all(c, 0, 0);
    lv_obj_set_style_radius(c, 0, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
    return c;
}

static void set_hand_line(lv_obj_t *line, lv_point_precise_t pts[2],
                          float cx, float cy, float angle_deg, float len) {
    float rad = (angle_deg - 90.0f) * (float)(M_PI / 180.0);
    pts[0].x = cx;
    pts[0].y = cy;
    pts[1].x = cx + cosf(rad) * len;
    pts[1].y = cy + sinf(rad) * len;
    lv_line_set_points(line, pts, 2);
}

static void format_time_12_24(const hw_time_t *t, bool use_24h,
                              int *out_hr, const char **out_ampm) {
    if (use_24h) {
        *out_hr = (int)t->hour;
        *out_ampm = "";
    } else {
        int h = (int)(t->hour % 12);
        if (h == 0) h = 12;
        *out_hr = h;
        *out_ampm = (t->hour >= 12) ? "PM" : "AM";
    }
}

static const char *ordinal_suffix(uint8_t day) {
    if (day >= 11 && day <= 13) return "th";
    switch (day % 10) {
        case 1:  return "st";
        case 2:  return "nd";
        case 3:  return "rd";
        default: return "th";
    }
}

static void format_steps_comma(uint32_t steps, char *out, size_t len) {
    if (steps >= 1000U) {
        snprintf(out, len, "%lu,%03lu",
                 (unsigned long)(steps / 1000U),
                 (unsigned long)(steps % 1000U));
    } else {
        snprintf(out, len, "%lu", (unsigned long)steps);
    }
}

static lv_obj_t *make_rect_obj(lv_obj_t *parent, int x, int y, int w, int h,
                               int r, uint32_t color_hex) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(color_hex), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_style_radius(o, r, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static lv_obj_t *make_lbl(lv_obj_t *parent, const char *txt,
                          const lv_font_t *font, uint32_t color_hex) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color_hex), 0);
    return l;
}

static lv_obj_t *make_styled_line(lv_obj_t *parent, const lv_point_precise_t *pts,
                                  uint32_t pt_cnt, uint32_t color_hex, int width,
                                  bool rounded) {
    lv_obj_t *ln = lv_line_create(parent);
    lv_line_set_points(ln, pts, pt_cnt);
    lv_obj_set_style_line_color(ln, lv_color_hex(color_hex), 0);
    lv_obj_set_style_line_width(ln, width, 0);
    lv_obj_set_style_line_rounded(ln, rounded, 0);
    return ln;
}

/* --- Custom Crisp 5x7 Dot-Matrix Digit (Face 2) --- */

static void create_dot_digit(lv_obj_t *parent, dot_digit_t *d,
                             int x, int y, int dot_sz, int gap) {
    int idx = 0;
    for (int r = 0; r < 7; r++) {
        for (int c = 0; c < 5; c++) {
            lv_obj_t *cell = make_rect_obj(parent,
                x + c * (dot_sz + gap),
                y + r * (dot_sz + gap),
                dot_sz, dot_sz, LV_RADIUS_CIRCLE, COL_BG);
            lv_obj_add_flag(cell, LV_OBJ_FLAG_HIDDEN);
            d->dots[idx++] = cell;
        }
    }
    d->last_val = 0xFF;
}

static void update_dot_digit(dot_digit_t *d, uint8_t val, uint32_t color_hex) {
    if (val > 9 || d->last_val == val) return;
    d->last_val = val;
    int idx = 0;
    for (int r = 0; r < 7; r++) {
        uint8_t row_bits = s_dot_font[val][r];
        for (int c = 0; c < 5; c++) {
            bool on = (row_bits & (1U << (4 - c))) != 0;
            lv_obj_t *cell = d->dots[idx++];
            if (!cell) continue;
            if (on) {
                lv_obj_set_style_bg_color(cell, lv_color_hex(color_hex), 0);
                lv_obj_remove_flag(cell, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_add_flag(cell, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}

/* --- Custom Crisp Solid 7-Segment Digit (Faces 6, 7, 9, 10, 11) --- */

static void create_seg_digit(lv_obj_t *parent, seg_digit_t *d,
                             int x, int y, int w, int h,
                             int t_vert, int t_horiz, int r,
                             int skew_px, uint32_t color_hex) {
    int half = h / 2;
    int g = (t_vert >= 10) ? 2 : 1;
    int s_top = skew_px;
    int s_mid = skew_px / 2;
    int s_bot = 0;

    /* a: top horiz */
    d->seg[0] = make_rect_obj(parent, x + t_vert / 2 + s_top, y,
                              w - t_vert, t_horiz, r, color_hex);
    /* b: top-right vert */
    d->seg[1] = make_rect_obj(parent, x + w - t_vert + s_mid + (skew_px / 4),
                              y + t_horiz / 2 + g,
                              t_vert, half - t_horiz / 2 - g * 2, r, color_hex);
    /* c: bottom-right vert */
    d->seg[2] = make_rect_obj(parent, x + w - t_vert + s_bot + (skew_px / 4),
                              y + half + g,
                              t_vert, half - t_horiz / 2 - g * 2, r, color_hex);
    /* d: bottom horiz */
    d->seg[3] = make_rect_obj(parent, x + t_vert / 2 + s_bot, y + h - t_horiz,
                              w - t_vert, t_horiz, r, color_hex);
    /* e: bottom-left vert */
    d->seg[4] = make_rect_obj(parent, x + s_bot + (skew_px / 4),
                              y + half + g,
                              t_vert, half - t_horiz / 2 - g * 2, r, color_hex);
    /* f: top-left vert */
    d->seg[5] = make_rect_obj(parent, x + s_mid + (skew_px / 4),
                              y + t_horiz / 2 + g,
                              t_vert, half - t_horiz / 2 - g * 2, r, color_hex);
    /* g: middle horiz */
    d->seg[6] = make_rect_obj(parent, x + t_vert / 2 + s_mid,
                              y + half - t_horiz / 2,
                              w - t_vert, t_horiz, r, color_hex);
    d->last_val = 0xFF;
}

static void update_seg_digit(seg_digit_t *d, uint8_t val) {
    if (val > 9 || d->last_val == val) return;
    d->last_val = val;
    uint8_t mask = s_seg_map[val];
    for (int i = 0; i < 7; i++) {
        if (!d->seg[i]) continue;
        if (mask & (1U << i)) lv_obj_remove_flag(d->seg[i], LV_OBJ_FLAG_HIDDEN);
        else                  lv_obj_add_flag(d->seg[i], LV_OBJ_FLAG_HIDDEN);
    }
}

/* ============================================================================
 * Face 0: Minimal Analog
 *   12/3/6/9, dot ticks, white hr/min + red-orange sec lv_line, date at 6 o'clock
 *   NO battery %
 * ============================================================================ */
static lv_obj_t *make_face_0_minimal_analog(lv_obj_t *parent) {
    lv_obj_t *c = make_face_root(parent);

    lv_obj_t *n12 = make_lbl(c, "12", &lv_font_montserrat_28, WF_COL_SOFT_WHITE);
    lv_obj_align(n12, LV_ALIGN_TOP_MID, 0, 62);
    lv_obj_t *n6 = make_lbl(c, "6", &lv_font_montserrat_28, WF_COL_SOFT_WHITE);
    lv_obj_align(n6, LV_ALIGN_BOTTOM_MID, 0, -62);
    lv_obj_t *n9 = make_lbl(c, "9", &lv_font_montserrat_28, WF_COL_SOFT_WHITE);
    lv_obj_align(n9, LV_ALIGN_LEFT_MID, 44, 0);
    lv_obj_t *n3 = make_lbl(c, "3", &lv_font_montserrat_28, WF_COL_SOFT_WHITE);
    lv_obj_align(n3, LV_ALIGN_RIGHT_MID, -44, 0);

    for (int i = 0; i < 12; i++) {
        if (i % 3 == 0) continue;
        float rad = ((float)i * 30.0f - 90.0f) * (float)(M_PI / 180.0);
        int dx = (int)(205.0f + cosf(rad) * 146.0f) - 4;
        int dy = (int)(251.0f + sinf(rad) * 158.0f) - 4;
        make_rect_obj(c, dx, dy, 8, 8, LV_RADIUS_CIRCLE, 0x4A5264);
    }

    s_f0_date = make_lbl(c, "Dec 27", &lv_font_montserrat_20, WF_COL_DIM_GRAY);
    lv_obj_align(s_f0_date, LV_ALIGN_CENTER, 0, 74);

    s_f0_hr  = lv_line_create(c);
    lv_obj_set_style_line_color(s_f0_hr, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_line_width(s_f0_hr, 8, 0);
    lv_obj_set_style_line_rounded(s_f0_hr, true, 0);

    s_f0_min = lv_line_create(c);
    lv_obj_set_style_line_color(s_f0_min, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_line_width(s_f0_min, 5, 0);
    lv_obj_set_style_line_rounded(s_f0_min, true, 0);

    s_f0_sec = lv_line_create(c);
    lv_obj_set_style_line_color(s_f0_sec, lv_color_hex(WF_COL_RED_ORANGE), 0);
    lv_obj_set_style_line_width(s_f0_sec, 3, 0);
    lv_obj_set_style_line_rounded(s_f0_sec, true, 0);

    lv_obj_t *hub = make_rect_obj(c, 196, 242, 18, 18, LV_RADIUS_CIRCLE, WF_COL_RED_ORANGE);
    lv_obj_set_style_border_width(hub, 3, 0);
    lv_obj_set_style_border_color(hub, lv_color_hex(COL_TEXT), 0);
    return c;
}

/* ============================================================================
 * Face 1: Typo Stack
 *   Left-aligned 4 lines (sun / 27th / 09:52 orange / AM-PM or 24H)
 *   NO battery %
 * ============================================================================ */
static lv_obj_t *make_face_1_typo_stack(lv_obj_t *parent) {
    lv_obj_t *c = make_face_root(parent);

    lv_obj_t *col = lv_obj_create(c);
    lv_obj_set_pos(col, 48, 96);
    lv_obj_set_size(col, 316, 312);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_set_style_pad_all(col, 0, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(col, 10, 0);
    lv_obj_remove_flag(col, LV_OBJ_FLAG_SCROLLABLE);

    s_f1_wday = make_lbl(col, "sun",   &lv_font_montserrat_48, COL_TEXT);
    s_f1_day  = make_lbl(col, "27th",  &lv_font_montserrat_48, COL_TEXT);
    s_f1_time = make_lbl(col, "09:52", &lv_font_montserrat_48, WF_COL_TYPO_ORANGE);
    s_f1_fmt  = make_lbl(col, "24H",   &lv_font_montserrat_48, COL_TEXT);
    return c;
}

/* ============================================================================
 * Face 2: Nothing Dot-Matrix
 *   Custom 5x7 dot-matrix circles (red-orange HH, white MM) + left Steps & Batt
 *   rings + bottom weather pill (NO top battery pill!)
 * ============================================================================ */
static lv_obj_t *make_face_2_nothing_matrix(lv_obj_t *parent) {
    lv_obj_t *c = make_face_root(parent);

    /* Left Battery ring (x=34, y=104, 120x120) */
    s_f2_batt_arc = lv_arc_create(c);
    lv_obj_set_pos(s_f2_batt_arc, 34, 104);
    lv_obj_set_size(s_f2_batt_arc, 120, 120);
    lv_arc_set_range(s_f2_batt_arc, 0, 100);
    lv_arc_set_bg_angles(s_f2_batt_arc, 0, 360);
    lv_arc_set_rotation(s_f2_batt_arc, 270);
    lv_obj_remove_style(s_f2_batt_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(s_f2_batt_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_color(s_f2_batt_arc, lv_color_hex(0x2E3442), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_f2_batt_arc, lv_color_hex(WF_COL_EMERALD), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(s_f2_batt_arc, 7, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_f2_batt_arc, 7, LV_PART_INDICATOR);

    lv_obj_t *b_tag = make_lbl(c, "BATT", &lv_font_montserrat_14, WF_COL_EMERALD);
    lv_obj_align_to(b_tag, s_f2_batt_arc, LV_ALIGN_CENTER, 0, -24);
    s_f2_batt_pct = make_lbl(c, "--%", &lv_font_montserrat_20, COL_TEXT);
    lv_obj_align_to(s_f2_batt_pct, s_f2_batt_arc, LV_ALIGN_CENTER, 0, 0);
    s_f2_batt_mv = make_lbl(c, "--V", &lv_font_montserrat_14, COL_SUB);
    lv_obj_align_to(s_f2_batt_mv, s_f2_batt_arc, LV_ALIGN_CENTER, 0, 22);

    /* Left Steps ring (x=34, y=252, 120x120) */
    s_f2_stp_arc = lv_arc_create(c);
    lv_obj_set_pos(s_f2_stp_arc, 34, 252);
    lv_obj_set_size(s_f2_stp_arc, 120, 120);
    lv_arc_set_range(s_f2_stp_arc, 0, 100);
    lv_arc_set_bg_angles(s_f2_stp_arc, 0, 360);
    lv_arc_set_rotation(s_f2_stp_arc, 270);
    lv_obj_remove_style(s_f2_stp_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(s_f2_stp_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_color(s_f2_stp_arc, lv_color_hex(0x2E3442), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_f2_stp_arc, lv_color_hex(WF_COL_RED_ORANGE), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(s_f2_stp_arc, 7, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_f2_stp_arc, 7, LV_PART_INDICATOR);

    lv_obj_t *s_tag = make_lbl(c, "STEPS", &lv_font_montserrat_14, WF_COL_RED_ORANGE);
    lv_obj_align_to(s_tag, s_f2_stp_arc, LV_ALIGN_CENTER, 0, -24);
    s_f2_stp_val = make_lbl(c, "0", &lv_font_montserrat_20, COL_TEXT);
    lv_obj_align_to(s_f2_stp_val, s_f2_stp_arc, LV_ALIGN_CENTER, 0, 0);
    lv_obj_t *s_unit = make_lbl(c, "goal", &lv_font_montserrat_14, COL_SUB);
    lv_obj_align_to(s_unit, s_f2_stp_arc, LV_ALIGN_CENTER, 0, 22);

    /* Right 5x7 dot-matrix HH (top, red-orange) and MM (bottom, white) */
    /* dot=12, gap=3 -> digit=72x102; pair=72+16+72=160px wide at x=204..364 */
    create_dot_digit(c, &s_f2_digits[0], 204, 114, 12, 3);
    create_dot_digit(c, &s_f2_digits[1], 292, 114, 12, 3);
    create_dot_digit(c, &s_f2_digits[2], 204, 248, 12, 3);
    create_dot_digit(c, &s_f2_digits[3], 292, 248, 12, 3);

    /* Bottom weather pill (safe zone: bottom >= 28px) */
    lv_obj_t *pill = make_rect_obj(c, 92, 426, 226, 42, 21, COL_BG);
    lv_obj_set_style_border_width(pill, 2, 0);
    lv_obj_set_style_border_color(pill, lv_color_hex(0x4A5264), 0);
    s_f2_wx_lbl = make_lbl(pill, "--C  LOCAL", &lv_font_montserrat_16, WF_COL_SOFT_WHITE);
    lv_obj_center(s_f2_wx_lbl);
    return c;
}

/* ============================================================================
 * Face 3: Editorial Roll
 *   Dimmed prev/next minute ghost above/below large centered HH:MM + red rule
 *   + centered top date (NO battery %)
 * ============================================================================ */
static lv_obj_t *make_face_3_editorial_roll(lv_obj_t *parent) {
    lv_obj_t *c = make_face_root(parent);

    s_f3_date = make_lbl(c, "SUN 27 DEC", &lv_font_montserrat_16, COL_SUB);
    lv_obj_set_style_text_letter_space(s_f3_date, 2, 0);
    lv_obj_align(s_f3_date, LV_ALIGN_TOP_MID, 0, 30);

    s_f3_prev = make_lbl(c, "33", &lv_font_montserrat_48, WF_COL_GHOST);
    lv_obj_align(s_f3_prev, LV_ALIGN_TOP_RIGHT, -64, 122);

    s_f3_time = make_lbl(c, "09:34", &lv_font_montserrat_48, COL_TEXT);
    lv_obj_align(s_f3_time, LV_ALIGN_CENTER, 0, -14);

    s_f3_ampm = make_lbl(c, "", &lv_font_montserrat_16, WF_COL_RED_ORANGE);
    lv_obj_align(s_f3_ampm, LV_ALIGN_CENTER, 0, 26);

    /* Crisp red horizontal divider */
    make_rect_obj(c, 34, 290, 342, 3, 1, COL_RED);

    s_f3_next = make_lbl(c, "35", &lv_font_montserrat_48, WF_COL_GHOST);
    lv_obj_align(s_f3_next, LV_ALIGN_TOP_RIGHT, -64, 316);

    s_f3_info = make_lbl(c, "0 STEPS", &lv_font_montserrat_16, WF_COL_DIM_GRAY);
    lv_obj_set_style_text_letter_space(s_f3_info, 1, 0);
    lv_obj_align(s_f3_info, LV_ALIGN_BOTTOM_MID, 0, -34);
    return c;
}

/* ============================================================================
 * Face 4: Dual-Tone Split
 *   Top big day + Month/Weekday, center large white HH : orange MM,
 *   bottom 3 real stats (Steps, Weather, Batt %)
 * ============================================================================ */
static lv_obj_t *make_face_4_dual_tone_split(lv_obj_t *parent) {
    lv_obj_t *c = make_face_root(parent);

    lv_obj_t *top = lv_obj_create(c);
    lv_obj_set_pos(top, 56, 72);
    lv_obj_set_size(top, 298, 72);
    lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(top, 0, 0);
    lv_obj_set_style_pad_all(top, 0, 0);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(top, 18, 0);
    lv_obj_remove_flag(top, LV_OBJ_FLAG_SCROLLABLE);

    s_f4_day = make_lbl(top, "27", &lv_font_montserrat_48, COL_TEXT);

    lv_obj_t *dcol = lv_obj_create(top);
    lv_obj_set_size(dcol, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(dcol, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(dcol, 0, 0);
    lv_obj_set_style_pad_all(dcol, 0, 0);
    lv_obj_set_flex_flow(dcol, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(dcol, 2, 0);
    lv_obj_remove_flag(dcol, LV_OBJ_FLAG_SCROLLABLE);

    s_f4_mon  = make_lbl(dcol, "December", &lv_font_montserrat_20, COL_TEXT);
    s_f4_wday = make_lbl(dcol, "Sunday",   &lv_font_montserrat_16, COL_SUB);

    /* Center Dual-Tone HH : MM */
    lv_obj_t *trow = lv_obj_create(c);
    lv_obj_set_pos(trow, 28, 198);
    lv_obj_set_size(trow, 354, 72);
    lv_obj_set_style_bg_opa(trow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(trow, 0, 0);
    lv_obj_set_style_pad_all(trow, 0, 0);
    lv_obj_set_flex_flow(trow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(trow, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(trow, 10, 0);
    lv_obj_remove_flag(trow, LV_OBJ_FLAG_SCROLLABLE);

    s_f4_hh = make_lbl(trow, "15", &lv_font_montserrat_48, COL_TEXT);
    make_lbl(trow, ":", &lv_font_montserrat_48, 0x4F5768);
    s_f4_mm = make_lbl(trow, "35", &lv_font_montserrat_48, WF_COL_SPLIT_ORG);

    s_f4_ampm = make_lbl(c, "", &lv_font_montserrat_16, COL_SUB);
    lv_obj_align(s_f4_ampm, LV_ALIGN_CENTER, 0, 34);

    /* Bottom 3 real stats */
    lv_obj_t *bot = lv_obj_create(c);
    lv_obj_set_pos(bot, 28, 344);
    lv_obj_set_size(bot, 354, 96);
    lv_obj_set_style_bg_opa(bot, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bot, 0, 0);
    lv_obj_set_style_pad_all(bot, 0, 0);
    lv_obj_set_flex_flow(bot, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bot, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(bot, LV_OBJ_FLAG_SCROLLABLE);

    /* Steps col */
    lv_obj_t *sc = lv_obj_create(bot);
    lv_obj_set_size(sc, 110, 84);
    lv_obj_set_style_bg_opa(sc, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(sc, 0, 0);
    lv_obj_set_style_pad_all(sc, 0, 0);
    lv_obj_remove_flag(sc, LV_OBJ_FLAG_SCROLLABLE);
    make_rect_obj(sc, 47, 4, 16, 6, 3, WF_COL_SPLIT_ORG);
    s_f4_stp = make_lbl(sc, "0", &lv_font_montserrat_20, COL_TEXT);
    lv_obj_align(s_f4_stp, LV_ALIGN_CENTER, 0, 0);
    lv_obj_t *sl = make_lbl(sc, "STEPS", &lv_font_montserrat_14, COL_SUB);
    lv_obj_align(sl, LV_ALIGN_BOTTOM_MID, 0, -4);

    /* Weather col */
    lv_obj_t *wc = lv_obj_create(bot);
    lv_obj_set_size(wc, 110, 84);
    lv_obj_set_style_bg_opa(wc, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(wc, 0, 0);
    lv_obj_set_style_pad_all(wc, 0, 0);
    lv_obj_remove_flag(wc, LV_OBJ_FLAG_SCROLLABLE);
    make_rect_obj(wc, 47, 4, 16, 6, 3, COL_AMBER);
    s_f4_wx = make_lbl(wc, "--C", &lv_font_montserrat_20, COL_TEXT);
    lv_obj_align(s_f4_wx, LV_ALIGN_CENTER, 0, 0);
    s_f4_wx_s = make_lbl(wc, "LOCAL", &lv_font_montserrat_14, COL_SUB);
    lv_obj_align(s_f4_wx_s, LV_ALIGN_BOTTOM_MID, 0, -4);

    /* Batt col */
    lv_obj_t *bc = lv_obj_create(bot);
    lv_obj_set_size(bc, 110, 84);
    lv_obj_set_style_bg_opa(bc, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bc, 0, 0);
    lv_obj_set_style_pad_all(bc, 0, 0);
    lv_obj_remove_flag(bc, LV_OBJ_FLAG_SCROLLABLE);
    make_rect_obj(bc, 47, 4, 16, 6, 3, WF_COL_EMERALD);
    s_f4_batt = make_lbl(bc, "--%", &lv_font_montserrat_20, COL_TEXT);
    lv_obj_align(s_f4_batt, LV_ALIGN_CENTER, 0, 0);
    lv_obj_t *bl = make_lbl(bc, "BATT", &lv_font_montserrat_14, COL_SUB);
    lv_obj_align(bl, LV_ALIGN_BOTTOM_MID, 0, -4);

    return c;
}

/* ============================================================================
 * Face 5: Cyan Teal Sport
 *   Top date, large mint-cyan #24E5B8 HH:MM, bottom #081E20 rounded panel with
 *   3 real lv_arc rings (Steps, Goal% via hw_steps_get_pct(), Kcal) + horiz batt bar
 * ============================================================================ */
static lv_obj_t *make_f5_ring(lv_obj_t *parent, int x, int y,
                              const char *title, uint32_t arc_col,
                              lv_obj_t **out_arc, lv_obj_t **out_val) {
    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_set_pos(arc, x, y);
    lv_obj_set_size(arc, 98, 98);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_rotation(arc, 270);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_color(arc, lv_color_hex(WF_COL_TEAL_TRACK), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(arc_col), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(arc, 7, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 7, LV_PART_INDICATOR);

    lv_obj_t *t = make_lbl(parent, title, &lv_font_montserrat_14, COL_SUB);
    lv_obj_align_to(t, arc, LV_ALIGN_CENTER, 0, -14);
    lv_obj_t *v = make_lbl(parent, "0", &lv_font_montserrat_20, COL_TEXT);
    lv_obj_align_to(v, arc, LV_ALIGN_CENTER, 0, 10);

    if (out_arc) *out_arc = arc;
    if (out_val) *out_val = v;
    return arc;
}

static lv_obj_t *make_face_5_cyan_teal_sport(lv_obj_t *parent) {
    lv_obj_t *c = make_face_root(parent);

    s_f5_date = make_lbl(c, "12 / 27  SUN", &lv_font_montserrat_20, WF_COL_TEAL);
    lv_obj_set_style_text_letter_space(s_f5_date, 2, 0);
    lv_obj_align(s_f5_date, LV_ALIGN_TOP_MID, 0, 44);

    s_f5_time = make_lbl(c, "10:08", &lv_font_montserrat_48, WF_COL_TEAL);
    lv_obj_align(s_f5_time, LV_ALIGN_TOP_MID, 0, 102);

    s_f5_ampm = make_lbl(c, "", &lv_font_montserrat_16, COL_SUB);
    lv_obj_align(s_f5_ampm, LV_ALIGN_TOP_MID, 0, 162);

    /* Dark-teal rounded panel (#081E20) */
    lv_obj_t *panel = make_rect_obj(c, 0, 224, WATCH_DISP_W, 278, 38, WF_COL_TEAL_PANEL);
    lv_obj_set_style_border_width(panel, 2, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(WF_COL_TEAL_BORDER), 0);
    lv_obj_set_style_border_side(panel, LV_BORDER_SIDE_TOP, 0);

    make_f5_ring(panel, 36,  34, "STEPS", WF_COL_TEAL, &s_f5_arc_stp,  &s_f5_val_stp);
    make_f5_ring(panel, 156, 34, "GOAL",  COL_CYAN,    &s_f5_arc_goal, &s_f5_val_goal);
    make_f5_ring(panel, 276, 34, "KCAL",  COL_AMBER,   &s_f5_arc_kcal, &s_f5_val_kcal);

    s_f5_batt_bar = lv_bar_create(panel);
    lv_obj_set_pos(s_f5_batt_bar, 64, 174);
    lv_obj_set_size(s_f5_batt_bar, 282, 10);
    lv_bar_set_range(s_f5_batt_bar, 0, 100);
    lv_obj_set_style_radius(s_f5_batt_bar, 5, LV_PART_MAIN);
    lv_obj_set_style_radius(s_f5_batt_bar, 5, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_f5_batt_bar, lv_color_hex(0x1A363A), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_f5_batt_bar, lv_color_hex(WF_COL_TEAL), LV_PART_INDICATOR);

    s_f5_batt_lbl = make_lbl(panel, "BATT --%", &lv_font_montserrat_16, WF_COL_SOFT_WHITE);
    lv_obj_align(s_f5_batt_lbl, LV_ALIGN_TOP_MID, 0, 200);
    return c;
}

/* ============================================================================
 * Face 6: Aulumu Tactical
 *   Tall stacked HH/MM center flanked by left vert bar (Steps + Watch Batt%)
 *   and right vert bar (Weather + Alarm)
 * ============================================================================ */
static lv_obj_t *make_face_6_aulumu_tactical(lv_obj_t *parent) {
    lv_obj_t *c = make_face_root(parent);

    s_f6_date = make_lbl(c, "SUN 27 DEC 2026", &lv_font_montserrat_14, 0x6C7587);
    lv_obj_set_style_text_letter_space(s_f6_date, 2, 0);
    lv_obj_align(s_f6_date, LV_ALIGN_TOP_MID, 0, 28);

    /* Center tall stacked HH / MM (2x56=112 + 16 gap = 128px wide, x=141..269) */
    create_seg_digit(c, &s_f6_digits[0], 141, 92,  56, 126, 11, 11, 4, 0, COL_TEXT);
    create_seg_digit(c, &s_f6_digits[1], 213, 92,  56, 126, 11, 11, 4, 0, COL_TEXT);
    create_seg_digit(c, &s_f6_digits[2], 141, 242, 56, 126, 11, 11, 4, 0, 0xC8D0DE);
    create_seg_digit(c, &s_f6_digits[3], 213, 242, 56, 126, 11, 11, 4, 0, 0xC8D0DE);

    s_f6_ampm = make_lbl(c, "", &lv_font_montserrat_14, COL_SUB);
    lv_obj_align(s_f6_ampm, LV_ALIGN_TOP_MID, 0, 384);

    /* Left column (x=30..124) */
    s_f6_stp_val = make_lbl(c, "0", &lv_font_montserrat_20, COL_TEXT);
    lv_obj_set_pos(s_f6_stp_val, 30, 92);
    lv_obj_t *sl = make_lbl(c, "STEPS", &lv_font_montserrat_14, COL_SUB);
    lv_obj_set_pos(sl, 30, 118);

    s_f6_stp_bar = lv_bar_create(c);
    lv_obj_set_pos(s_f6_stp_bar, 34, 158);
    lv_obj_set_size(s_f6_stp_bar, 10, 134);
    lv_bar_set_range(s_f6_stp_bar, 0, 100);
    lv_obj_set_style_bg_color(s_f6_stp_bar, lv_color_hex(0x262B36), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_f6_stp_bar, lv_color_hex(WF_COL_SPLIT_ORG), LV_PART_INDICATOR);

    lv_obj_t *wl = make_lbl(c, "WATCH", &lv_font_montserrat_14, COL_SUB);
    lv_obj_set_pos(wl, 30, 318);
    s_f6_batt_val = make_lbl(c, "--%", &lv_font_montserrat_20, WF_COL_EMERALD);
    lv_obj_set_pos(s_f6_batt_val, 30, 340);

    /* Right column (x=286..380, right-aligned) */
    s_f6_wx_val = make_lbl(c, "--C", &lv_font_montserrat_20, COL_AMBER);
    lv_obj_align(s_f6_wx_val, LV_ALIGN_TOP_RIGHT, -30, 92);
    lv_obj_t *wxl = make_lbl(c, "WEATH", &lv_font_montserrat_14, COL_SUB);
    lv_obj_align(wxl, LV_ALIGN_TOP_RIGHT, -30, 118);

    s_f6_wx_bar = lv_bar_create(c);
    lv_obj_set_pos(s_f6_wx_bar, 366, 158);
    lv_obj_set_size(s_f6_wx_bar, 10, 134);
    lv_bar_set_range(s_f6_wx_bar, 0, 100);
    lv_bar_set_value(s_f6_wx_bar, 50, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_f6_wx_bar, lv_color_hex(0x262B36), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_f6_wx_bar, lv_color_hex(COL_CYAN), LV_PART_INDICATOR);

    lv_obj_t *al = make_lbl(c, "ALARM", &lv_font_montserrat_14, COL_SUB);
    lv_obj_align(al, LV_ALIGN_TOP_RIGHT, -30, 318);
    s_f6_alm_val = make_lbl(c, "OFF", &lv_font_montserrat_20, COL_TEXT);
    lv_obj_align(s_f6_alm_val, LV_ALIGN_TOP_RIGHT, -30, 340);

    lv_obj_t *foot = make_lbl(c, "S3WATCH", &lv_font_montserrat_14, COL_SUB);
    lv_obj_set_style_text_letter_space(foot, 3, 0);
    lv_obj_align(foot, LV_ALIGN_BOTTOM_MID, 0, -30);
    return c;
}

/* ============================================================================
 * Face 7: Aulumu Tech HUD
 *   Top-left date, large stacked HH/MM left, amber #E09132 seconds right inside
 *   crisp geometric lv_line HUD accents, bottom-left battery %
 * ============================================================================ */
static lv_obj_t *make_face_7_aulumu_hud(lv_obj_t *parent) {
    lv_obj_t *c = make_face_root(parent);

    /* Crisp geometric amber HUD lines strictly inside safe zone */
    s_f7_tri[0].x = 266; s_f7_tri[0].y = 56;
    s_f7_tri[1].x = 278; s_f7_tri[1].y = 36;
    s_f7_tri[2].x = 290; s_f7_tri[2].y = 56;
    s_f7_tri[3].x = 266; s_f7_tri[3].y = 56;
    make_styled_line(c, s_f7_tri, 4, WF_COL_HUD_LINE, 2, true);

    s_f7_tick_l[0].x = 58; s_f7_tick_l[0].y = 74;
    s_f7_tick_l[1].x = 186; s_f7_tick_l[1].y = 74;
    make_styled_line(c, s_f7_tick_l, 2, WF_COL_HUD_LINE, 2, false);

    s_f7_tick_r[0].x = 334; s_f7_tick_r[0].y = 54;
    s_f7_tick_r[1].x = 314; s_f7_tick_r[1].y = 74;
    make_styled_line(c, s_f7_tick_r, 2, WF_COL_HUD_LINE, 2, true);

    s_f7_poly_r[0].x = 240; s_f7_poly_r[0].y = 136;
    s_f7_poly_r[1].x = 326; s_f7_poly_r[1].y = 136;
    s_f7_poly_r[2].x = 360; s_f7_poly_r[2].y = 178;
    s_f7_poly_r[3].x = 360; s_f7_poly_r[3].y = 316;
    s_f7_poly_r[4].x = 242; s_f7_poly_r[4].y = 432;
    make_styled_line(c, s_f7_poly_r, 5, WF_COL_HUD_LINE, 2, true);

    s_f7_poly_bl[0].x = 46;  s_f7_poly_bl[0].y = 312;
    s_f7_poly_bl[1].x = 46;  s_f7_poly_bl[1].y = 412;
    s_f7_poly_bl[2].x = 86;  s_f7_poly_bl[2].y = 452;
    s_f7_poly_bl[3].x = 214; s_f7_poly_bl[3].y = 452;
    make_styled_line(c, s_f7_poly_bl, 4, WF_COL_HUD_LINE, 2, true);

    s_f7_vbar[0].x = 224; s_f7_vbar[0].y = 266;
    s_f7_vbar[1].x = 224; s_f7_vbar[1].y = 350;
    make_styled_line(c, s_f7_vbar, 2, WF_COL_HUD_LINE, 3, true);

    make_rect_obj(c, 232, 428, 9, 9, LV_RADIUS_CIRCLE, WF_COL_HUD_LINE);

    s_f7_date = make_lbl(c, "SUN 27 DEC", &lv_font_montserrat_20, 0xE4E9F2);
    lv_obj_set_pos(s_f7_date, 64, 42);

    /* Left giant stacked HH / MM */
    create_seg_digit(c, &s_f7_digits[0], 62,  106, 62, 128, 12, 12, 4, 0, COL_TEXT);
    create_seg_digit(c, &s_f7_digits[1], 140, 106, 62, 128, 12, 12, 4, 0, COL_TEXT);
    create_seg_digit(c, &s_f7_digits[2], 62,  260, 62, 128, 12, 12, 4, 0, COL_TEXT);
    create_seg_digit(c, &s_f7_digits[3], 140, 260, 62, 128, 12, 12, 4, 0, COL_TEXT);

    /* Right amber seconds inside geometric frame */
    s_f7_sec = make_lbl(c, "16", &lv_font_montserrat_48, WF_COL_HUD_AMBER);
    lv_obj_set_pos(s_f7_sec, 264, 174);

    s_f7_ampm = make_lbl(c, "", &lv_font_montserrat_16, WF_COL_HUD_AMBER);
    lv_obj_set_pos(s_f7_ampm, 272, 236);

    s_f7_batt = make_lbl(c, "--%", &lv_font_montserrat_28, WF_COL_SOFT_WHITE);
    lv_obj_set_pos(s_f7_batt, 84, 408);

    lv_obj_t *tag = make_lbl(c, "S3WATCH", &lv_font_montserrat_14, WF_COL_HUD_LINE);
    lv_obj_set_style_text_letter_space(tag, 2, 0);
    lv_obj_set_pos(tag, 252, 336);
    return c;
}

/* ============================================================================
 * Face 8: Emerald Stealth Analog
 *   4 emerald #22C55E dots (12/3/6/9), crisp emerald thick lv_line hands + hub
 *   NO battery %
 * ============================================================================ */
static lv_obj_t *make_face_8_emerald_analog(lv_obj_t *parent) {
    lv_obj_t *c = make_face_root(parent);

    /* Solid dark-emerald dial medallion (no alpha/blur/shadow) */
    make_rect_obj(c, 75, 121, 260, 260, LV_RADIUS_CIRCLE, 0x051B0E);
    make_rect_obj(c, 120, 166, 170, 170, LV_RADIUS_CIRCLE, 0x082A16);

    /* 4 emerald dots: 12 / 3 / 6 / 9 */
    make_rect_obj(c, 200, 44,  10, 10, LV_RADIUS_CIRCLE, WF_COL_EMERALD);
    make_rect_obj(c, 358, 246, 10, 10, LV_RADIUS_CIRCLE, WF_COL_EMERALD);
    make_rect_obj(c, 200, 448, 10, 10, LV_RADIUS_CIRCLE, WF_COL_EMERALD);
    make_rect_obj(c, 42,  246, 10, 10, LV_RADIUS_CIRCLE, WF_COL_EMERALD);

    s_f8_hr = lv_line_create(c);
    lv_obj_set_style_line_color(s_f8_hr, lv_color_hex(WF_COL_EMERALD), 0);
    lv_obj_set_style_line_width(s_f8_hr, 10, 0);
    lv_obj_set_style_line_rounded(s_f8_hr, true, 0);

    s_f8_min = lv_line_create(c);
    lv_obj_set_style_line_color(s_f8_min, lv_color_hex(WF_COL_EMERALD_HI), 0);
    lv_obj_set_style_line_width(s_f8_min, 7, 0);
    lv_obj_set_style_line_rounded(s_f8_min, true, 0);

    s_f8_sec = lv_line_create(c);
    lv_obj_set_style_line_color(s_f8_sec, lv_color_hex(WF_COL_EMERALD), 0);
    lv_obj_set_style_line_width(s_f8_sec, 3, 0);
    lv_obj_set_style_line_rounded(s_f8_sec, true, 0);

    lv_obj_t *hub = make_rect_obj(c, 196, 242, 18, 18, LV_RADIUS_CIRCLE, 0x091A0F);
    lv_obj_set_style_border_width(hub, 3, 0);
    lv_obj_set_style_border_color(hub, lv_color_hex(WF_COL_EMERALD_HI), 0);
    make_rect_obj(c, 202, 248, 6, 6, LV_RADIUS_CIRCLE, WF_COL_EMERALD_HI);
    return c;
}

/* ============================================================================
 * Face 9: Emerald Ribbon Minimal
 *   Sleek solid emerald pill accent backdrop on pure black, clean green #39D349
 *   stacked HH/MM + 1 clean smaller row SUN · DEC 27 (ZERO extra numbers!)
 * ============================================================================ */
static lv_obj_t *make_face_9_emerald_ribbon(lv_obj_t *parent) {
    lv_obj_t *c = make_face_root(parent);

    /* Sleek solid layered emerald pill accent backdrop (zero rotation/alpha) */
    make_rect_obj(c, 92,  66, 226, 368, 113, WF_COL_RIBBON_BG1);
    make_rect_obj(c, 128, 102, 154, 296, 77, WF_COL_RIBBON_BG2);

    /* Clean green #39D349 stacked HH / MM */
    create_seg_digit(c, &s_f9_digits[0], 132, 92,  62, 124, 11, 11, 5, 0, WF_COL_EMERALD_TXT);
    create_seg_digit(c, &s_f9_digits[1], 216, 92,  62, 124, 11, 11, 5, 0, WF_COL_EMERALD_TXT);
    create_seg_digit(c, &s_f9_digits[2], 132, 242, 62, 124, 11, 11, 5, 0, WF_COL_EMERALD_TXT);
    create_seg_digit(c, &s_f9_digits[3], 216, 242, 62, 124, 11, 11, 5, 0, WF_COL_EMERALD_TXT);

    s_f9_date = make_lbl(c, "SUN . DEC 27", &lv_font_montserrat_20, WF_COL_RIBBON_DATE);
    lv_obj_set_style_text_letter_space(s_f9_date, 2, 0);
    lv_obj_align(s_f9_date, LV_ALIGN_TOP_MID, 0, 392);
    return c;
}

/* ============================================================================
 * Face 10: Champagne Serif Editorial
 *   Champagne-gold #D2A884 tall centered HH:MM + SUN DEC 27 at bottom
 *   ZERO icons!
 * ============================================================================ */
static lv_obj_t *make_face_10_champagne_serif(lv_obj_t *parent) {
    lv_obj_t *c = make_face_root(parent);

    /* High-contrast editorial tall digits (thick 10px vert stems, crisp 5px serif horiz bars) */
    /* Total width: 58*4 + 14*2 + 28(colon) = 288px, centered at x=61..349, y=136..304 */
    create_seg_digit(c, &s_f10_digits[0], 61,  136, 56, 168, 10, 5, 2, 0, WF_COL_CHAMPAGNE);
    create_seg_digit(c, &s_f10_digits[1], 131, 136, 56, 168, 10, 5, 2, 0, WF_COL_CHAMPAGNE);

    /* Colon dots */
    make_rect_obj(c, 200, 192, 10, 10, LV_RADIUS_CIRCLE, WF_COL_CHAMPAGNE);
    make_rect_obj(c, 200, 238, 10, 10, LV_RADIUS_CIRCLE, WF_COL_CHAMPAGNE);

    create_seg_digit(c, &s_f10_digits[2], 223, 136, 56, 168, 10, 5, 2, 0, WF_COL_CHAMPAGNE);
    create_seg_digit(c, &s_f10_digits[3], 293, 136, 56, 168, 10, 5, 2, 0, WF_COL_CHAMPAGNE);

    s_f10_date = make_lbl(c, "SUN DEC 27", &lv_font_montserrat_20, WF_COL_CHAMP_SUB);
    lv_obj_set_style_text_letter_space(s_f10_date, 3, 0);
    lv_obj_align(s_f10_date, LV_ALIGN_BOTTOM_MID, 0, -56);
    return c;
}

/* ============================================================================
 * Face 11: Nike Bold Italic
 *   Bold stacked white HH/MM centered (ZERO left icons!) + bottom pill
 *   (w=312, h=46, r=23) showing DAY FULLMONTH DD (fits 1 line for all 12 months!)
 * ============================================================================ */
static lv_obj_t *make_face_11_nike_bold(lv_obj_t *parent) {
    lv_obj_t *c = make_face_root(parent);

    /* Bold italic-skewed stacked white HH / MM (skew_px=14) */
    create_seg_digit(c, &s_f11_digits[0], 112, 76,  72, 144, 17, 17, 5, 14, COL_TEXT);
    create_seg_digit(c, &s_f11_digits[1], 212, 76,  72, 144, 17, 17, 5, 14, COL_TEXT);
    create_seg_digit(c, &s_f11_digits[2], 112, 244, 72, 144, 17, 17, 5, 14, COL_TEXT);
    create_seg_digit(c, &s_f11_digits[3], 212, 244, 72, 144, 17, 17, 5, 14, COL_TEXT);

    /* Bottom pill: exact spec width=312, height=46, radius=23, bottom margin >= 28px */
    lv_obj_t *pill = make_rect_obj(c, (WATCH_DISP_W - 312) / 2, WATCH_DISP_H - 28 - 46,
                                   312, 46, 23, WF_COL_NIKE_PILL);
    s_f11_pill_lbl = make_lbl(pill, "WED SEPTEMBER 28", &lv_font_montserrat_16, 0xF3F5F8);
    lv_obj_set_style_text_letter_space(s_f11_pill_lbl, 1, 0);
    lv_label_set_long_mode(s_f11_pill_lbl, LV_LABEL_LONG_CLIP);
    lv_obj_center(s_f11_pill_lbl);
    return c;
}

/* ============================================================================
 * Picker & Refresh Logic
 * ============================================================================ */

static void show_active_face(void) {
    for (int i = 0; i < WF_COUNT; i++) {
        if (!s_faces[i]) continue;
        if (i == s_wf_idx) lv_obj_remove_flag(s_faces[i], LV_OBJ_FLAG_HIDDEN);
        else               lv_obj_add_flag(s_faces[i], LV_OBJ_FLAG_HIDDEN);
    }
    if (s_picker_blbl) {
        char buf[40];
        snprintf(buf, sizeof(buf), "%d/%d  %s", s_wf_idx + 1, WF_COUNT, s_wf_names[s_wf_idx]);
        lv_label_set_text(s_picker_blbl, buf);
    }
}

static void refresh_values(bool force) {
    hw_time_t   t;
    hw_pwr_t    pwr;
    watch_cfg_t cfg;
    hw_rtc_get(&t);
    hw_pwr_get(&pwr);
    net_cfg_get(&cfg);
    uint32_t steps = hw_imu_get_steps();
    int goal_pct = hw_steps_get_pct();
    if (goal_pct < 0) goal_pct = 0;
    if (goal_pct > 100) goal_pct = 100;

    bool face_changed = force || (s_last_face != s_wf_idx);
    bool sec_changed  = face_changed || (s_last_sec != (int)t.sec);
    bool min_changed  = face_changed || (s_last_min != (int)t.min) || (s_last_hour != (int)t.hour) ||
                        (s_last_use24h != cfg.use_24h);
    bool day_changed  = face_changed || (s_last_day != (int)t.day);
    bool batt_changed = face_changed || (s_last_batt != pwr.batt_pct);
    bool stp_changed  = face_changed || (s_last_steps != steps);
    bool alm_changed  = face_changed || (s_last_alarm_en != cfg.alarm_en) ||
                        (s_last_alarm_hr != (int)cfg.alarm_hr) ||
                        (s_last_alarm_mn != (int)cfg.alarm_min);

    if (!sec_changed && !min_changed && !day_changed && !batt_changed && !stp_changed && !alm_changed) {
        return;
    }

    int disp_hr = 0;
    const char *ampm = "";
    format_time_12_24(&t, cfg.use_24h, &disp_hr, &ampm);
    uint8_t wday = t.wday % 7;
    uint8_t mon  = (t.month >= 1 && t.month <= 12) ? (t.month - 1) : 0;

    char buf[48];
    char stp_buf[20];
    format_steps_comma(steps, stp_buf, sizeof(stp_buf));

    switch (s_wf_idx) {
    case 0: /* Minimal Analog */
        if (sec_changed && s_f0_hr && s_f0_min && s_f0_sec) {
            set_hand_line(s_f0_hr,  s_f0_pts_hr,  205.0f, 251.0f,
                          (float)(t.hour % 12) * 30.0f + (float)t.min * 0.5f, 88.0f);
            set_hand_line(s_f0_min, s_f0_pts_min, 205.0f, 251.0f,
                          (float)t.min * 6.0f + (float)t.sec * 0.1f, 128.0f);
            set_hand_line(s_f0_sec, s_f0_pts_sec, 205.0f, 251.0f,
                          (float)t.sec * 6.0f, 140.0f);
        }
        if (day_changed && s_f0_date) {
            snprintf(buf, sizeof(buf), "%s %u", s_mon_cap[mon], (unsigned)t.day);
            lv_label_set_text(s_f0_date, buf);
        }
        break;

    case 1: /* Typo Stack */
        if (day_changed && s_f1_wday && s_f1_day) {
            lv_label_set_text(s_f1_wday, s_wday_lo[wday]);
            snprintf(buf, sizeof(buf), "%u%s", (unsigned)t.day, ordinal_suffix(t.day));
            lv_label_set_text(s_f1_day, buf);
        }
        if (min_changed && s_f1_time && s_f1_fmt) {
            snprintf(buf, sizeof(buf), "%02d:%02u", disp_hr, (unsigned)t.min);
            lv_label_set_text(s_f1_time, buf);
            lv_label_set_text(s_f1_fmt, cfg.use_24h ? "24H" : ampm);
        }
        break;

    case 2: /* Nothing Dot-Matrix */
        if (min_changed) {
            update_dot_digit(&s_f2_digits[0], (uint8_t)(disp_hr / 10), WF_COL_RED_ORANGE);
            update_dot_digit(&s_f2_digits[1], (uint8_t)(disp_hr % 10), WF_COL_RED_ORANGE);
            update_dot_digit(&s_f2_digits[2], (uint8_t)(t.min / 10),   COL_TEXT);
            update_dot_digit(&s_f2_digits[3], (uint8_t)(t.min % 10),   COL_TEXT);
        }
        if (batt_changed) {
            if (s_f2_batt_arc) lv_arc_set_value(s_f2_batt_arc, pwr.batt_pct);
            if (s_f2_batt_pct) {
                snprintf(buf, sizeof(buf), "%d%%", pwr.batt_pct);
                lv_label_set_text(s_f2_batt_pct, buf);
            }
            if (s_f2_batt_mv) {
                int mv = pwr.batt_mv;
                snprintf(buf, sizeof(buf), "%d.%02dV", mv / 1000, (mv % 1000) / 10);
                lv_label_set_text(s_f2_batt_mv, buf);
            }
        }
        if (stp_changed) {
            if (s_f2_stp_arc) lv_arc_set_value(s_f2_stp_arc, goal_pct);
            if (s_f2_stp_val) lv_label_set_text(s_f2_stp_val, stp_buf);
        }
        if (face_changed && s_f2_wx_lbl) {
            snprintf(buf, sizeof(buf), "--C  %s", cfg.city[0] ? cfg.city : "LOCAL");
            lv_label_set_text(s_f2_wx_lbl, buf);
        }
        break;

    case 3: /* Editorial Roll */
        if (day_changed && s_f3_date) {
            snprintf(buf, sizeof(buf), "%s %u %s", s_wday_up[wday], (unsigned)t.day, s_mon_up[mon]);
            lv_label_set_text(s_f3_date, buf);
        }
        if (min_changed) {
            int p_min = ((int)t.min + 59) % 60;
            int n_min = ((int)t.min + 1) % 60;
            if (s_f3_prev) { snprintf(buf, sizeof(buf), "%02d", p_min); lv_label_set_text(s_f3_prev, buf); }
            if (s_f3_time) { snprintf(buf, sizeof(buf), "%02d:%02u", disp_hr, (unsigned)t.min); lv_label_set_text(s_f3_time, buf); }
            if (s_f3_ampm) lv_label_set_text(s_f3_ampm, cfg.use_24h ? "" : ampm);
            if (s_f3_next) { snprintf(buf, sizeof(buf), "%02d", n_min); lv_label_set_text(s_f3_next, buf); }
        }
        if (stp_changed && s_f3_info) {
            snprintf(buf, sizeof(buf), "%s STEPS", stp_buf);
            lv_label_set_text(s_f3_info, buf);
        }
        break;

    case 4: /* Dual-Tone Split */
        if (day_changed) {
            if (s_f4_day)  { snprintf(buf, sizeof(buf), "%u", (unsigned)t.day); lv_label_set_text(s_f4_day, buf); }
            if (s_f4_mon)  lv_label_set_text(s_f4_mon, s_mon_full_cap[mon]);
            if (s_f4_wday) lv_label_set_text(s_f4_wday, s_wday_full_cap[wday]);
        }
        if (min_changed) {
            if (s_f4_hh)   { snprintf(buf, sizeof(buf), "%02d", disp_hr); lv_label_set_text(s_f4_hh, buf); }
            if (s_f4_mm)   { snprintf(buf, sizeof(buf), "%02u", (unsigned)t.min); lv_label_set_text(s_f4_mm, buf); }
            if (s_f4_ampm) lv_label_set_text(s_f4_ampm, cfg.use_24h ? "" : ampm);
        }
        if (stp_changed && s_f4_stp) lv_label_set_text(s_f4_stp, stp_buf);
        if (face_changed && s_f4_wx_s) {
            snprintf(buf, sizeof(buf), "%s", cfg.city[0] ? cfg.city : "LOCAL");
            lv_label_set_text(s_f4_wx_s, buf);
        }
        if (batt_changed && s_f4_batt) {
            snprintf(buf, sizeof(buf), "%d%%", pwr.batt_pct);
            lv_label_set_text(s_f4_batt, buf);
        }
        break;

    case 5: /* Cyan Teal Sport */
        if (day_changed && s_f5_date) {
            snprintf(buf, sizeof(buf), "%02u / %02u  %s",
                     (unsigned)t.month, (unsigned)t.day, s_wday_up[wday]);
            lv_label_set_text(s_f5_date, buf);
        }
        if (min_changed) {
            if (s_f5_time) { snprintf(buf, sizeof(buf), "%02d:%02u", disp_hr, (unsigned)t.min); lv_label_set_text(s_f5_time, buf); }
            if (s_f5_ampm) lv_label_set_text(s_f5_ampm, cfg.use_24h ? "" : ampm);
        }
        if (stp_changed) {
            uint32_t kcal = (steps * 4U) / 100U;
            int kcal_pct = (int)((kcal * 100U) / 400U);
            if (kcal_pct > 100) kcal_pct = 100;
            if (s_f5_arc_stp)  lv_arc_set_value(s_f5_arc_stp, goal_pct);
            if (s_f5_val_stp)  lv_label_set_text(s_f5_val_stp, stp_buf);
            if (s_f5_arc_goal) lv_arc_set_value(s_f5_arc_goal, goal_pct);
            if (s_f5_val_goal) { snprintf(buf, sizeof(buf), "%d%%", goal_pct); lv_label_set_text(s_f5_val_goal, buf); }
            if (s_f5_arc_kcal) lv_arc_set_value(s_f5_arc_kcal, kcal_pct);
            if (s_f5_val_kcal) { snprintf(buf, sizeof(buf), "%lu", (unsigned long)kcal); lv_label_set_text(s_f5_val_kcal, buf); }
        }
        if (batt_changed) {
            if (s_f5_batt_bar) lv_bar_set_value(s_f5_batt_bar, pwr.batt_pct, LV_ANIM_OFF);
            if (s_f5_batt_lbl) {
                snprintf(buf, sizeof(buf), "%s%d%%", pwr.charging ? "CHG " : "BATT ", pwr.batt_pct);
                lv_label_set_text(s_f5_batt_lbl, buf);
            }
        }
        break;

    case 6: /* Aulumu Tactical */
        if (day_changed && s_f6_date) {
            snprintf(buf, sizeof(buf), "%s %u %s %u",
                     s_wday_up[wday], (unsigned)t.day, s_mon_up[mon], (unsigned)t.year);
            lv_label_set_text(s_f6_date, buf);
        }
        if (min_changed) {
            update_seg_digit(&s_f6_digits[0], (uint8_t)(disp_hr / 10));
            update_seg_digit(&s_f6_digits[1], (uint8_t)(disp_hr % 10));
            update_seg_digit(&s_f6_digits[2], (uint8_t)(t.min / 10));
            update_seg_digit(&s_f6_digits[3], (uint8_t)(t.min % 10));
            if (s_f6_ampm) lv_label_set_text(s_f6_ampm, cfg.use_24h ? "" : ampm);
        }
        if (stp_changed) {
            if (s_f6_stp_val) { snprintf(buf, sizeof(buf), "%lu", (unsigned long)steps); lv_label_set_text(s_f6_stp_val, buf); }
            if (s_f6_stp_bar) lv_bar_set_value(s_f6_stp_bar, goal_pct, LV_ANIM_OFF);
        }
        if (batt_changed && s_f6_batt_val) {
            snprintf(buf, sizeof(buf), "%d%%", pwr.batt_pct);
            lv_label_set_text(s_f6_batt_val, buf);
        }
        if (alm_changed && s_f6_alm_val) {
            if (cfg.alarm_en) snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned)cfg.alarm_hr, (unsigned)cfg.alarm_min);
            else              snprintf(buf, sizeof(buf), "OFF");
            lv_label_set_text(s_f6_alm_val, buf);
        }
        break;

    case 7: /* Aulumu Tech HUD */
        if (day_changed && s_f7_date) {
            snprintf(buf, sizeof(buf), "%s %u %s", s_wday_up[wday], (unsigned)t.day, s_mon_up[mon]);
            lv_label_set_text(s_f7_date, buf);
        }
        if (min_changed) {
            update_seg_digit(&s_f7_digits[0], (uint8_t)(disp_hr / 10));
            update_seg_digit(&s_f7_digits[1], (uint8_t)(disp_hr % 10));
            update_seg_digit(&s_f7_digits[2], (uint8_t)(t.min / 10));
            update_seg_digit(&s_f7_digits[3], (uint8_t)(t.min % 10));
            if (s_f7_ampm) lv_label_set_text(s_f7_ampm, cfg.use_24h ? "" : ampm);
        }
        if (sec_changed && s_f7_sec) {
            snprintf(buf, sizeof(buf), "%02u", (unsigned)t.sec);
            lv_label_set_text(s_f7_sec, buf);
        }
        if (batt_changed && s_f7_batt) {
            snprintf(buf, sizeof(buf), "%d%%", pwr.batt_pct);
            lv_label_set_text(s_f7_batt, buf);
        }
        break;

    case 8: /* Emerald Stealth Analog */
        if (sec_changed && s_f8_hr && s_f8_min && s_f8_sec) {
            set_hand_line(s_f8_hr,  s_f8_pts_hr,  205.0f, 251.0f,
                          (float)(t.hour % 12) * 30.0f + (float)t.min * 0.5f, 90.0f);
            set_hand_line(s_f8_min, s_f8_pts_min, 205.0f, 251.0f,
                          (float)t.min * 6.0f + (float)t.sec * 0.1f, 134.0f);
            set_hand_line(s_f8_sec, s_f8_pts_sec, 205.0f, 251.0f,
                          (float)t.sec * 6.0f, 146.0f);
        }
        break;

    case 9: /* Emerald Ribbon Minimal */
        if (min_changed) {
            update_seg_digit(&s_f9_digits[0], (uint8_t)(disp_hr / 10));
            update_seg_digit(&s_f9_digits[1], (uint8_t)(disp_hr % 10));
            update_seg_digit(&s_f9_digits[2], (uint8_t)(t.min / 10));
            update_seg_digit(&s_f9_digits[3], (uint8_t)(t.min % 10));
        }
        if ((day_changed || min_changed) && s_f9_date) {
            if (cfg.use_24h) {
                snprintf(buf, sizeof(buf), "%s . %s %u", s_wday_up[wday], s_mon_up[mon], (unsigned)t.day);
            } else {
                snprintf(buf, sizeof(buf), "%s . %s %u %s", s_wday_up[wday], s_mon_up[mon], (unsigned)t.day, ampm);
            }
            lv_label_set_text(s_f9_date, buf);
        }
        break;

    case 10: /* Champagne Serif Editorial */
        if (min_changed) {
            update_seg_digit(&s_f10_digits[0], (uint8_t)(disp_hr / 10));
            update_seg_digit(&s_f10_digits[1], (uint8_t)(disp_hr % 10));
            update_seg_digit(&s_f10_digits[2], (uint8_t)(t.min / 10));
            update_seg_digit(&s_f10_digits[3], (uint8_t)(t.min % 10));
        }
        if ((day_changed || min_changed) && s_f10_date) {
            if (cfg.use_24h) {
                snprintf(buf, sizeof(buf), "%s %s %u", s_wday_up[wday], s_mon_up[mon], (unsigned)t.day);
            } else {
                snprintf(buf, sizeof(buf), "%s %s %u %s", s_wday_up[wday], s_mon_up[mon], (unsigned)t.day, ampm);
            }
            lv_label_set_text(s_f10_date, buf);
        }
        break;

    case 11: /* Nike Bold Italic */
        if (min_changed) {
            update_seg_digit(&s_f11_digits[0], (uint8_t)(disp_hr / 10));
            update_seg_digit(&s_f11_digits[1], (uint8_t)(disp_hr % 10));
            update_seg_digit(&s_f11_digits[2], (uint8_t)(t.min / 10));
            update_seg_digit(&s_f11_digits[3], (uint8_t)(t.min % 10));
        }
        if ((day_changed || min_changed) && s_f11_pill_lbl) {
            if (cfg.use_24h) {
                snprintf(buf, sizeof(buf), "%s %s %u", s_wday_up[wday], s_mon_full_up[mon], (unsigned)t.day);
            } else {
                snprintf(buf, sizeof(buf), "%s %s %u %s", s_wday_up[wday], s_mon_full_up[mon], (unsigned)t.day, ampm);
            }
            lv_label_set_text(s_f11_pill_lbl, buf);
        }
        break;

    default:
        break;
    }

    s_last_face     = s_wf_idx;
    s_last_sec      = (int)t.sec;
    s_last_min      = (int)t.min;
    s_last_hour     = (int)t.hour;
    s_last_day      = (int)t.day;
    s_last_batt     = pwr.batt_pct;
    s_last_steps    = steps;
    s_last_use24h   = cfg.use_24h;
    s_last_alarm_en = cfg.alarm_en;
    s_last_alarm_hr = (int)cfg.alarm_hr;
    s_last_alarm_mn = (int)cfg.alarm_min;
}

/* --- Live Visual Watchface Picker Mode --- */

bool scr_watchface_picker_open(void) {
    return s_picker_mode;
}

void scr_watchface_picker_step(int delta) {
    if (!s_picker_mode) return;
    s_wf_idx = (s_wf_idx + delta + WF_COUNT) % WF_COUNT;
    hw_motor_pulse(14);
    show_active_face();
    refresh_values(true);
}

void scr_watchface_lp_feedback(int pct) {
    if (!s_lp_arc) return;
    if (pct <= 0) {
        lv_obj_add_flag(s_lp_arc, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(s_lp_arc, LV_OBJ_FLAG_HIDDEN);
        lv_arc_set_value(s_lp_arc, pct > 100 ? 100 : pct);
    }
}

static void set_picker_ui_visible(bool vis) {
    s_picker_mode = vis;
    lv_obj_t *pobjs[5] = { s_picker_frame, s_picker_badge, s_picker_prev, s_picker_next, s_picker_apply };
    for (int i = 0; i < 5; i++) {
        if (!pobjs[i]) continue;
        if (vis) lv_obj_remove_flag(pobjs[i], LV_OBJ_FLAG_HIDDEN);
        else     lv_obj_add_flag(pobjs[i], LV_OBJ_FLAG_HIDDEN);
    }
}

static void on_pick_prev(lv_event_t *e) {
    (void)e;
    scr_watchface_picker_step(-1);
}

static void on_pick_next(lv_event_t *e) {
    (void)e;
    scr_watchface_picker_step(1);
}

static void on_pick_apply(lv_event_t *e) {
    (void)e;
    watch_cfg_t cfg;
    net_cfg_get(&cfg);
    cfg.watchface_id = (uint8_t)s_wf_idx;
    net_cfg_save(&cfg);
    set_picker_ui_visible(false);
    hw_motor_pulse(30);
    show_active_face();
    refresh_values(true);
}

void scr_watchface_open_picker(void) {
    if (s_picker_mode || !s_root) return;
    set_picker_ui_visible(true);
    show_active_face();
    refresh_values(true);
}

static void timer_cb(lv_timer_t *t) {
    (void)t;
    refresh_values(false);
}

/* ============================================================================
 * Screen Lifecycle
 * ============================================================================ */

void scr_watchface_create(lv_obj_t *scr) {
    watch_cfg_t cfg;
    net_cfg_get(&cfg);
    s_wf_idx      = (cfg.watchface_id < WF_COUNT) ? (int)cfg.watchface_id : 0;
    s_picker_mode = false;
    s_last_face   = -1;

    s_root = lv_obj_create(scr);
    lv_obj_set_size(s_root, WATCH_DISP_W, WATCH_DISP_H);
    lv_obj_center(s_root);
    watch_style_screen(s_root);

    s_faces[0]  = make_face_0_minimal_analog(s_root);
    s_faces[1]  = make_face_1_typo_stack(s_root);
    s_faces[2]  = make_face_2_nothing_matrix(s_root);
    s_faces[3]  = make_face_3_editorial_roll(s_root);
    s_faces[4]  = make_face_4_dual_tone_split(s_root);
    s_faces[5]  = make_face_5_cyan_teal_sport(s_root);
    s_faces[6]  = make_face_6_aulumu_tactical(s_root);
    s_faces[7]  = make_face_7_aulumu_hud(s_root);
    s_faces[8]  = make_face_8_emerald_analog(s_root);
    s_faces[9]  = make_face_9_emerald_ribbon(s_root);
    s_faces[10] = make_face_10_champagne_serif(s_root);
    s_faces[11] = make_face_11_nike_bold(s_root);

    /* 2000ms long-press feedback ring (hidden until held >= 300ms) */
    s_lp_arc = lv_arc_create(s_root);
    lv_obj_set_size(s_lp_arc, 308, 308);
    lv_obj_center(s_lp_arc);
    lv_arc_set_range(s_lp_arc, 0, 100);
    lv_arc_set_bg_angles(s_lp_arc, 0, 360);
    lv_arc_set_rotation(s_lp_arc, 270);
    lv_obj_remove_style(s_lp_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(s_lp_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_opa(s_lp_arc, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_lp_arc, lv_color_hex(COL_CYAN), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(s_lp_arc, 6, LV_PART_INDICATOR);
    lv_obj_add_flag(s_lp_arc, LV_OBJ_FLAG_HIDDEN);

    /* Live Visual Watchface Picker overlays (hidden by default) */
    s_picker_frame = lv_obj_create(s_root);
    lv_obj_set_size(s_picker_frame, WATCH_DISP_W - 28, WATCH_DISP_H - 28);
    lv_obj_center(s_picker_frame);
    lv_obj_set_style_bg_opa(s_picker_frame, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_picker_frame, 3, 0);
    lv_obj_set_style_border_color(s_picker_frame, lv_color_hex(COL_CYAN), 0);
    lv_obj_set_style_radius(s_picker_frame, 66, 0);
    lv_obj_remove_flag(s_picker_frame, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s_picker_frame, LV_OBJ_FLAG_SCROLLABLE);

    s_picker_badge = lv_obj_create(s_root);
    lv_obj_set_size(s_picker_badge, 248, 36);
    lv_obj_align(s_picker_badge, LV_ALIGN_TOP_MID, 0, WATCH_SAFE_TOP);
    lv_obj_set_style_bg_color(s_picker_badge, lv_color_hex(COL_CARD2), 0);
    lv_obj_set_style_bg_opa(s_picker_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_picker_badge, 1, 0);
    lv_obj_set_style_border_color(s_picker_badge, lv_color_hex(COL_CYAN), 0);
    lv_obj_set_style_radius(s_picker_badge, 18, 0);
    lv_obj_remove_flag(s_picker_badge, LV_OBJ_FLAG_SCROLLABLE);

    s_picker_blbl = lv_label_create(s_picker_badge);
    lv_obj_set_style_text_color(s_picker_blbl, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_picker_blbl, &lv_font_montserrat_16, 0);
    lv_obj_center(s_picker_blbl);

    s_picker_prev = watch_create_pill_btn(s_root, LV_SYMBOL_LEFT, COL_CARD2, 52, 52, on_pick_prev);
    lv_obj_set_pos(s_picker_prev, 18, (WATCH_DISP_H - 52) / 2);

    s_picker_next = watch_create_pill_btn(s_root, LV_SYMBOL_RIGHT, COL_CARD2, 52, 52, on_pick_next);
    lv_obj_set_pos(s_picker_next, WATCH_DISP_W - 18 - 52, (WATCH_DISP_H - 52) / 2);

    s_picker_apply = watch_create_pill_btn(s_root, "Apply", COL_GREEN, 168, 48, on_pick_apply);
    lv_obj_align(s_picker_apply, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);

    set_picker_ui_visible(false);
    show_active_face();
    refresh_values(true);
    s_timer = lv_timer_create(timer_cb, 500, NULL);
}

void scr_watchface_destroy(void) {
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_picker_mode   = false;
    s_last_face     = -1;
    s_last_sec      = -1;
    s_last_min      = -1;
    s_last_hour     = -1;
    s_last_day      = -1;
    s_last_batt     = -1;
    s_last_steps    = UINT32_MAX;
    s_last_alarm_hr = -1;
    s_last_alarm_mn = -1;

    s_root = NULL;
    s_lp_arc = NULL;
    s_picker_frame = s_picker_badge = s_picker_blbl = NULL;
    s_picker_prev = s_picker_next = s_picker_apply = NULL;
    for (int i = 0; i < WF_COUNT; i++) s_faces[i] = NULL;

    s_f0_hr = s_f0_min = s_f0_sec = s_f0_date = NULL;
    s_f1_wday = s_f1_day = s_f1_time = s_f1_fmt = NULL;
    s_f2_batt_arc = s_f2_batt_pct = s_f2_batt_mv = NULL;
    s_f2_stp_arc = s_f2_stp_val = s_f2_wx_lbl = NULL;
    for (int i = 0; i < 4; i++) {
        s_f2_digits[i].last_val = 0xFF;
        for (int j = 0; j < 35; j++) s_f2_digits[i].dots[j] = NULL;
        s_f6_digits[i].last_val = 0xFF;
        s_f7_digits[i].last_val = 0xFF;
        s_f9_digits[i].last_val = 0xFF;
        s_f10_digits[i].last_val = 0xFF;
        s_f11_digits[i].last_val = 0xFF;
        for (int j = 0; j < 7; j++) {
            s_f6_digits[i].seg[j]  = NULL;
            s_f7_digits[i].seg[j]  = NULL;
            s_f9_digits[i].seg[j]  = NULL;
            s_f10_digits[i].seg[j] = NULL;
            s_f11_digits[i].seg[j] = NULL;
        }
    }
    s_f3_date = s_f3_prev = s_f3_time = s_f3_ampm = s_f3_next = s_f3_info = NULL;
    s_f4_day = s_f4_mon = s_f4_wday = s_f4_hh = s_f4_mm = s_f4_ampm = NULL;
    s_f4_stp = s_f4_wx = s_f4_wx_s = s_f4_batt = NULL;
    s_f5_date = s_f5_time = s_f5_ampm = NULL;
    s_f5_arc_stp = s_f5_val_stp = s_f5_arc_goal = s_f5_val_goal = NULL;
    s_f5_arc_kcal = s_f5_val_kcal = s_f5_batt_bar = s_f5_batt_lbl = NULL;
    s_f6_date = s_f6_stp_val = s_f6_stp_bar = s_f6_batt_val = NULL;
    s_f6_wx_val = s_f6_wx_bar = s_f6_alm_val = s_f6_ampm = NULL;
    s_f7_date = s_f7_sec = s_f7_batt = s_f7_ampm = NULL;
    s_f8_hr = s_f8_min = s_f8_sec = NULL;
    s_f9_date = NULL;
    s_f10_date = NULL;
    s_f11_pill_lbl = NULL;
}
