#include "ui_router.h"
#include "hw_board.h"
#include "watch_icons.h"
#include "watch_theme.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define ORB_COUNT      12
#define HEX_R          112.0f
#define HEX_H          97.0f
#define CENTER_X       205.0f
#define CENTER_Y       228.0f

#define PAN_MIN_X     -172.0f
#define PAN_MAX_X      172.0f
#define PAN_MIN_Y     -198.0f
#define PAN_MAX_Y      104.0f

#define DRAG_THRESH_PX 10
#define SNAP_EPS       0.5f

typedef enum {
    L_ICON_WATCHFACE = -1,
    L_ICON_INBOX     = -2,
    L_ICON_POWER     = -3,
    L_ICON_GAMES     = -4
} launcher_custom_icon_t;

typedef struct {
    const char  *name;
    int          icon_id; /* >=0: watch_icon_id_t, <0: launcher_custom_icon_t */
    uint32_t     bg;
    uint32_t     fg;
    screen_id_t  target;
    float        gx;
    float        gy;
} orb_spec_t;

/* 12 orbs on a clean symmetrical airy hexagonal lattice (R=112px, H=97px).
 * Center (0,0) + 6 inner ring + 5 outer ring (including SCR_GAMES).
 */
static const orb_spec_t s_specs[ORB_COUNT] = {
    { "Watchface",     L_ICON_WATCHFACE, 0xFFFFFF, 0x111418, SCR_WATCHFACE,       0.0f,           0.0f },
    /* Inner Ring (6 orbs) */
    { "Clock",         WICON_CLOCK,      0xFF8C00, 0xFFFFFF, SCR_CLOCK,           HEX_R,          0.0f },
    { "Steps",         WICON_STEPS,      0xB7FF1A, 0x111418, SCR_STEPS,           HEX_R * 0.5f,  -HEX_H },
    { "Weather",       WICON_WEATHER,    0x38A5FF, 0xFFFFFF, SCR_WEATHER,        -HEX_R * 0.5f,  -HEX_H },
    { "Calendar",      WICON_CALENDAR,   0xFF2E4C, 0xFFFFFF, SCR_CALENDAR,       -HEX_R,          0.0f },
    { "Flashlight",    WICON_FLASHLIGHT, 0xF5F7FA, 0x111418, SCR_FLASHLIGHT,     -HEX_R * 0.5f,   HEX_H },
    { "Notifications", L_ICON_INBOX,     0x2EE54A, 0x111418, SCR_NOTIFICATIONS,   HEX_R * 0.5f,   HEX_H },
    /* Outer Ring (5 orbs) */
    { "Music",         WICON_MUSIC,      0xFF2257, 0xFFFFFF, SCR_MUSIC_REMOTE,   -HEX_R * 1.5f,  -HEX_H },
    { "Settings",      WICON_SETTINGS,   0x6B5BFF, 0xFFFFFF, SCR_SETTINGS,        HEX_R * 1.5f,  -HEX_H },
    { "Power",         L_ICON_POWER,     0xFF3B30, 0xFFFFFF, SCR_POWER,          -HEX_R * 1.5f,   HEX_H },
    { "Calculator",    WICON_CALC,       0x2F6BFF, 0xFFFFFF, SCR_CALCULATOR,      HEX_R * 1.5f,   HEX_H },
    { "Games",         L_ICON_GAMES,     0xFF5A26, 0xFFFFFF, SCR_GAMES,           0.0f,           HEX_H * 2.0f },
};

static lv_obj_t   *s_stage       = NULL;
static lv_obj_t   *s_orbs[ORB_COUNT];
static lv_obj_t   *s_icons[ORB_COUNT];
static lv_obj_t   *s_lbl_name    = NULL;
static lv_timer_t *s_anim_tmr    = NULL;

/* Smooth critically-damped pan state (NO gyro, NO zoom, 0% idle CPU) */
static float s_pan_x       = 0.0f;
static float s_pan_y       = 0.0f;
static float s_target_x    = 0.0f;
static float s_target_y    = 0.0f;
static int   s_focused_idx = 0;

/* Drag tracking */
static bool  s_dragging     = false;
static bool  s_drag_moved   = false;
static int   s_drag_start_x = 0;
static int   s_drag_start_y = 0;
static float s_pan_start_x  = 0.0f;
static float s_pan_start_y  = 0.0f;
static int   s_last_ptr_x   = 0;
static int   s_last_ptr_y   = 0;
static float s_vel_x        = 0.0f;
static float s_vel_y        = 0.0f;

static float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float rubber_band(float val, float lo, float hi) {
    if (val > hi) return hi + (val - hi) * 0.28f;
    if (val < lo) return lo + (val - lo) * 0.28f;
    return val;
}

static lv_obj_t *build_custom_icon(lv_obj_t *parent, int icon_id, uint32_t fg) {
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_set_size(c, 36, 36);
    lv_obj_center(c);
    lv_obj_set_style_bg_opa(c, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(c, 0, 0);
    lv_obj_set_style_pad_all(c, 0, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);

    if (icon_id == L_ICON_WATCHFACE) {
        /* Crisp mini analog dial on white orb */
        lv_obj_t *ring = watch_icon_box(c, 30, 30, 0xFFFFFF, LV_RADIUS_CIRCLE, 0, 0);
        lv_obj_set_style_border_width(ring, 2, 0);
        lv_obj_set_style_border_color(ring, lv_color_hex(0x20242C), 0);
        watch_icon_box(c, 3, 10, fg, 2, 0, -5);
        watch_icon_box(c, 9, 3, fg, 2, 4, 0);
        watch_icon_box(c, 3, 10, 0xE6A800, 1, 0, 5);
        watch_icon_box(c, 5, 5, fg, LV_RADIUS_CIRCLE, 0, 0);
    } else if (icon_id == L_ICON_INBOX) {
        /* Crisp chat/notification bubble */
        lv_obj_t *l = lv_label_create(c);
        lv_label_set_text(l, LV_SYMBOL_BELL);
        lv_obj_set_style_text_color(l, lv_color_hex(fg), 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_28, 0);
        lv_obj_center(l);
    } else if (icon_id == L_ICON_POWER) {
        lv_obj_t *l = lv_label_create(c);
        lv_label_set_text(l, LV_SYMBOL_POWER);
        lv_obj_set_style_text_color(l, lv_color_hex(fg), 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_28, 0);
        lv_obj_center(l);
    } else {
        /* L_ICON_GAMES: crisp minimal controller silhouette */
        watch_icon_box(c, 30, 16, fg, 8, 0, 0);
        /* D-pad left */
        watch_icon_box(c, 8, 3, 0xFF5A26, 1, -7, 0);
        watch_icon_box(c, 3, 8, 0xFF5A26, 1, -7, 0);
        /* Buttons right */
        watch_icon_box(c, 4, 4, 0xFF5A26, LV_RADIUS_CIRCLE, 5, -2);
        watch_icon_box(c, 4, 4, 0xFF5A26, LV_RADIUS_CIRCLE, 9, 2);
    }
    return c;
}

static void apply_layout(void) {
    for (int i = 0; i < ORB_COUNT; i++) {
        if (!s_orbs[i]) continue;
        float rx = s_specs[i].gx + s_pan_x;
        float ry = s_specs[i].gy + s_pan_y;
        float dist = sqrtf(rx * rx + ry * ry);

        /* Airy fisheye: 92px at center -> 58px at outer edges */
        float t = clampf(dist / 245.0f, 0.0f, 1.0f);
        int sz = (int)(92.0f - 34.0f * (t * t) + 0.5f);
        if (sz < 58) sz = 58;
        if (sz > 92) sz = 92;

        /* Gentle radial pull for balanced framing */
        float compress = 1.0f - 0.06f * (t * t);
        int px = (int)(CENTER_X + rx * compress - (float)sz * 0.5f + 0.5f);
        int py = (int)(CENTER_Y + ry * compress - (float)sz * 0.5f + 0.5f);

        lv_obj_set_size(s_orbs[i], sz, sz);
        lv_obj_set_pos(s_orbs[i], px, py);
        if (s_icons[i]) {
            lv_obj_center(s_icons[i]);
        }

        bool is_focus = (i == s_focused_idx && !s_dragging);
        lv_obj_set_style_border_width(s_orbs[i], is_focus ? 3 : 0, 0);
    }
}

static void stop_anim_timer(void) {
    if (s_anim_tmr) {
        lv_timer_delete(s_anim_tmr);
        s_anim_tmr = NULL;
    }
}

static void anim_cb(lv_timer_t *t) {
    (void)t;
    if (s_dragging) {
        return;
    }

    float dx = s_target_x - s_pan_x;
    float dy = s_target_y - s_pan_y;

    if (fabsf(dx) < SNAP_EPS && fabsf(dy) < SNAP_EPS) {
        s_pan_x = s_target_x;
        s_pan_y = s_target_y;
        apply_layout();
        stop_anim_timer(); /* 0% idle CPU once settled */
        return;
    }

    /* Critically-damped smooth ease-out (ZERO dizzy bounce) */
    s_pan_x += dx * 0.22f;
    s_pan_y += dy * 0.22f;
    apply_layout();
}

static void start_anim_timer(void) {
    if (!s_anim_tmr) {
        s_anim_tmr = lv_timer_create(anim_cb, 16, NULL);
    }
}

static void focus_app(int idx) {
    if (idx < 0 || idx >= ORB_COUNT) return;
    s_focused_idx = idx;
    s_target_x = clampf(-s_specs[idx].gx, PAN_MIN_X, PAN_MAX_X);
    s_target_y = clampf(-s_specs[idx].gy, PAN_MIN_Y, PAN_MAX_Y);
    if (s_lbl_name) {
        lv_label_set_text(s_lbl_name, s_specs[idx].name);
    }
    start_anim_timer();
}

static void drag_handle_event(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t pt;
    lv_indev_get_point(indev, &pt);

    if (code == LV_EVENT_PRESSED) {
        s_dragging     = true;
        s_drag_moved   = false;
        s_drag_start_x = s_last_ptr_x = pt.x;
        s_drag_start_y = s_last_ptr_y = pt.y;
        s_pan_start_x  = s_pan_x;
        s_pan_start_y  = s_pan_y;
        s_vel_x = s_vel_y = 0.0f;
        stop_anim_timer();
    } else if (code == LV_EVENT_PRESSING && s_dragging) {
        int total_dx = pt.x - s_drag_start_x;
        int total_dy = pt.y - s_drag_start_y;
        if (!s_drag_moved && (abs(total_dx) + abs(total_dy) > DRAG_THRESH_PX)) {
            s_drag_moved = true;
        }
        if (s_drag_moved) {
            s_vel_x = (float)(pt.x - s_last_ptr_x) * 0.85f;
            s_vel_y = (float)(pt.y - s_last_ptr_y) * 0.85f;
            s_last_ptr_x = pt.x;
            s_last_ptr_y = pt.y;
            s_pan_x = rubber_band(s_pan_start_x + (float)total_dx, PAN_MIN_X, PAN_MAX_X);
            s_pan_y = rubber_band(s_pan_start_y + (float)total_dy, PAN_MIN_Y, PAN_MAX_Y);
            apply_layout();
        }
    } else if (code == LV_EVENT_RELEASED && s_dragging) {
        s_dragging = false;
        if (s_drag_moved) {
            float proj_x = clampf(s_pan_x + s_vel_x * 4.0f, PAN_MIN_X, PAN_MAX_X);
            float proj_y = clampf(s_pan_y + s_vel_y * 4.0f, PAN_MIN_Y, PAN_MAX_Y);
            int   best   = 0;
            float best_d = 1e9f;
            for (int i = 0; i < ORB_COUNT; i++) {
                float ox = s_specs[i].gx + proj_x;
                float oy = s_specs[i].gy + proj_y;
                float d  = ox * ox + oy * oy;
                if (d < best_d) {
                    best_d = d;
                    best   = i;
                }
            }
            focus_app(best);
            apply_layout();
        }
    }
}

static void on_orb_event(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_RELEASED) {
        drag_handle_event(e);
        return;
    }
    if (code == LV_EVENT_CLICKED) {
        if (s_drag_moved) return;
        int idx = (int)(intptr_t)lv_event_get_user_data(e);
        if (idx < 0 || idx >= ORB_COUNT) return;

        float dist_to_target = sqrtf((s_pan_x - s_target_x) * (s_pan_x - s_target_x) +
                                     (s_pan_y - s_target_y) * (s_pan_y - s_target_y));

        if (idx == s_focused_idx && dist_to_target < 18.0f) {
            /* Tap 2 on centered orb -> LAUNCH! */
            hw_motor_pulse(16);
            ui_navigate(s_specs[idx].target);
        } else {
            /* Tap 1 on non-center orb -> smoothly slide to center */
            hw_motor_pulse(10);
            focus_app(idx);
            apply_layout();
        }
    }
}

void scr_launcher_create(lv_obj_t *scr) {
    s_pan_x       = 0.0f;
    s_pan_y       = 0.0f;
    s_target_x    = 0.0f;
    s_target_y    = 0.0f;
    s_focused_idx = 0;
    s_dragging    = false;
    s_drag_moved  = false;
    s_vel_x = s_vel_y = 0.0f;

    s_stage = lv_obj_create(scr);
    lv_obj_set_size(s_stage, WATCH_DISP_W, WATCH_DISP_H);
    lv_obj_center(s_stage);
    watch_style_screen(s_stage);
    lv_obj_add_flag(s_stage, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_stage, drag_handle_event, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s_stage, drag_handle_event, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(s_stage, drag_handle_event, LV_EVENT_RELEASED, NULL);

    /* Subtle fixed center target ring (106x106, thin dark-gray border) */
    lv_obj_t *reticle = lv_obj_create(s_stage);
    lv_obj_set_size(reticle, 106, 106);
    lv_obj_set_pos(reticle, (int)(CENTER_X - 53.0f), (int)(CENTER_Y - 53.0f));
    lv_obj_set_style_bg_opa(reticle, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(reticle, 2, 0);
    lv_obj_set_style_border_color(reticle, lv_color_hex(0x3A404D), 0);
    lv_obj_set_style_radius(reticle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(reticle, 0, 0);
    lv_obj_set_style_pad_all(reticle, 0, 0);
    lv_obj_remove_flag(reticle, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(reticle, LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < ORB_COUNT; i++) {
        lv_obj_t *btn = lv_button_create(s_stage);
        lv_obj_set_style_bg_color(btn, lv_color_hex(s_specs[i].bg), 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(btn, i == 0 ? 3 : 0, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        lv_obj_set_style_pad_all(btn, 0, 0);

        lv_obj_add_event_cb(btn, on_orb_event, LV_EVENT_PRESSED, (void *)(intptr_t)i);
        lv_obj_add_event_cb(btn, on_orb_event, LV_EVENT_PRESSING, (void *)(intptr_t)i);
        lv_obj_add_event_cb(btn, on_orb_event, LV_EVENT_RELEASED, (void *)(intptr_t)i);
        lv_obj_add_event_cb(btn, on_orb_event, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        if (s_specs[i].icon_id >= 0) {
            s_icons[i] = watch_icon_build(btn, (watch_icon_id_t)s_specs[i].icon_id, s_specs[i].fg);
        } else {
            s_icons[i] = build_custom_icon(btn, s_specs[i].icon_id, s_specs[i].fg);
        }
        s_orbs[i] = btn;
    }

    /* Bottom safe-zone minimal pill showing ONLY the focused app name */
    lv_obj_t *pill = lv_obj_create(scr);
    lv_obj_set_size(pill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_min_width(pill, 128, 0);
    lv_obj_set_style_bg_color(pill, lv_color_hex(0x12151C), 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(pill, 1, 0);
    lv_obj_set_style_border_color(pill, lv_color_hex(0x2E3545), 0);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(pill, 0, 0);
    lv_obj_set_style_pad_ver(pill, 8, 0);
    lv_obj_set_style_pad_hor(pill, 22, 0);
    lv_obj_remove_flag(pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(pill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(pill, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);

    s_lbl_name = lv_label_create(pill);
    lv_label_set_text(s_lbl_name, s_specs[0].name);
    lv_obj_set_style_text_color(s_lbl_name, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_lbl_name, &lv_font_montserrat_16, 0);
    lv_obj_center(s_lbl_name);

    apply_layout();
}

void scr_launcher_destroy(void) {
    stop_anim_timer();
    s_stage = NULL;
    s_lbl_name = NULL;
    for (int i = 0; i < ORB_COUNT; i++) {
        s_orbs[i] = NULL;
        s_icons[i] = NULL;
    }
}
