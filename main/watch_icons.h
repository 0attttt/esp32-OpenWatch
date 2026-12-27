#ifndef WATCH_ICONS_H
#define WATCH_ICONS_H

#include <stdint.h>
#include "lvgl.h"

/* Crisp vector-style geometric icons for the 9 Apple Watch Honeycomb orbs.
 * Zero transform_scale, zero shadows, instant 60 FPS rendering in LVGL v9.
 */
typedef enum {
    WICON_CLOCK = 0,
    WICON_STEPS,
    WICON_CALENDAR,
    WICON_WEATHER,
    WICON_WATCHFACE,
    WICON_MUSIC,
    WICON_CALC,
    WICON_FLASHLIGHT,
    WICON_SETTINGS
} watch_icon_id_t;

static inline lv_obj_t *watch_icon_box(lv_obj_t *parent, int w, int h,
                                       uint32_t bg_hex, int radius, int ox, int oy) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_set_size(o, w, h);
    lv_obj_align(o, LV_ALIGN_CENTER, ox, oy);
    lv_obj_set_style_bg_color(o, lv_color_hex(bg_hex), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static inline lv_obj_t *watch_icon_build(lv_obj_t *parent, watch_icon_id_t id, uint32_t fg) {
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_set_size(c, 36, 36);
    lv_obj_center(c);
    lv_obj_set_style_bg_opa(c, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(c, 0, 0);
    lv_obj_set_style_pad_all(c, 0, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);

    switch (id) {
        case WICON_CLOCK: {
            lv_obj_t *ring = watch_icon_box(c, 28, 28, 0x000000, LV_RADIUS_CIRCLE, 0, 0);
            lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(ring, 3, 0);
            lv_obj_set_style_border_color(ring, lv_color_hex(fg), 0);
            watch_icon_box(c, 3, 9, fg, 2, 0, -4);
            watch_icon_box(c, 8, 3, fg, 2, 4, 0);
            break;
        }
        case WICON_STEPS: {
            /* Dual shoe/activity pads */
            watch_icon_box(c, 10, 14, fg, 5, -6, -3);
            watch_icon_box(c, 8, 8, fg, LV_RADIUS_CIRCLE, -6, 8);
            watch_icon_box(c, 10, 14, fg, 5, 6, 3);
            watch_icon_box(c, 8, 8, fg, LV_RADIUS_CIRCLE, 6, -8);
            break;
        }
        case WICON_CALENDAR: {
            lv_obj_t *frame = watch_icon_box(c, 26, 26, 0x000000, 6, 0, 1);
            lv_obj_set_style_bg_opa(frame, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(frame, 2, 0);
            lv_obj_set_style_border_color(frame, lv_color_hex(fg), 0);
            watch_icon_box(c, 26, 7, fg, 3, 0, -8);
            watch_icon_box(c, 4, 4, fg, 1, -6, 2);
            watch_icon_box(c, 4, 4, fg, 1, 0, 2);
            watch_icon_box(c, 4, 4, fg, 1, 6, 2);
            watch_icon_box(c, 4, 4, fg, 1, -6, 8);
            watch_icon_box(c, 4, 4, fg, 1, 0, 8);
            break;
        }
        case WICON_WEATHER: {
            /* Sun peeking behind cloud pill */
            watch_icon_box(c, 14, 14, 0xFFE066, LV_RADIUS_CIRCLE, 7, -6);
            watch_icon_box(c, 24, 12, fg, 6, -2, 5);
            watch_icon_box(c, 14, 14, fg, LV_RADIUS_CIRCLE, -5, 0);
            break;
        }
        case WICON_WATCHFACE: {
            /* Mini square smartwatch silhouette + hands */
            lv_obj_t *body = watch_icon_box(c, 24, 28, 0x000000, 7, 0, 0);
            lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(body, 3, 0);
            lv_obj_set_style_border_color(body, lv_color_hex(fg), 0);
            watch_icon_box(c, 3, 8, fg, 2, 0, -3);
            watch_icon_box(c, 7, 3, fg, 2, 3, 1);
            break;
        }
        case WICON_MUSIC: {
            lv_obj_t *l = lv_label_create(c);
            lv_label_set_text(l, LV_SYMBOL_AUDIO);
            lv_obj_set_style_text_color(l, lv_color_hex(fg), 0);
            lv_obj_set_style_text_font(l, &lv_font_montserrat_28, 0);
            lv_obj_center(l);
            break;
        }
        case WICON_CALC: {
            /* 2x2 operator keypad (+ - x =) */
            watch_icon_box(c, 11, 11, fg, 3, -7, -7);
            watch_icon_box(c, 11, 11, fg, 3,  7, -7);
            watch_icon_box(c, 11, 11, fg, 3, -7,  7);
            watch_icon_box(c, 11, 11, 0xFFB020, 3, 7, 7);
            break;
        }
        case WICON_FLASHLIGHT: {
            /* Torch head + narrow handle */
            watch_icon_box(c, 18, 8, fg, 3, 0, -8);
            watch_icon_box(c, 10, 16, fg, 3, 0, 5);
            watch_icon_box(c, 14, 3, 0xFFB020, 1, 0, -14);
            break;
        }
        case WICON_SETTINGS:
        default: {
            lv_obj_t *l = lv_label_create(c);
            lv_label_set_text(l, LV_SYMBOL_SETTINGS);
            lv_obj_set_style_text_color(l, lv_color_hex(fg), 0);
            lv_obj_set_style_text_font(l, &lv_font_montserrat_28, 0);
            lv_obj_center(l);
            break;
        }
    }
    return c;
}

#endif /* WATCH_ICONS_H */
