#ifndef WATCH_THEME_H
#define WATCH_THEME_H

#include <stdint.h>
#include "lvgl.h"

/* Hardware-verified Safe Zone Constants (docs/display_safe_zone.md) */
#define WATCH_DISP_W            410
#define WATCH_DISP_H            502
#define WATCH_CORNER_RADIUS     78

#define WATCH_SAFE_TOP          22
#define WATCH_SAFE_BOTTOM       28
#define WATCH_SAFE_CORNER_X     58
#define WATCH_SAFE_BODY_X       26
#define WATCH_SAFE_BTN_X        48
#define WATCH_HEADER_H          62

/* True-black AMOLED Color Palette */
#define COL_BG                  0x000000
#define COL_CARD                0x14171D
#define COL_CARD2               0x1F242E
#define COL_TEXT                0xFFFFFF
#define COL_SUB                 0x8E95A2
#define COL_ORANGE              0xFF7A1A
#define COL_AMBER               0xFFB020
#define COL_GREEN               0x22C55E
#define COL_CYAN                0x24C6FF
#define COL_BLUE                0x2F7DFF
#define COL_PINK                0xFF4D8D
#define COL_PURPLE              0x9B6DFF
#define COL_RED                 0xFF3B30

static inline void watch_style_screen(lv_obj_t *scr) {
    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(scr, 0, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
}

static inline lv_obj_t *watch_create_header(lv_obj_t *parent,
                                            const char *left_txt,
                                            lv_event_cb_t left_cb,
                                            const char *title,
                                            const char *right_txt,
                                            lv_obj_t **out_right_lbl) {
    lv_obj_t *hdr = lv_obj_create(parent);
    lv_obj_set_size(hdr, WATCH_DISP_W, WATCH_HEADER_H);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(hdr, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_set_style_pad_top(hdr, WATCH_SAFE_TOP, 0);
    lv_obj_set_style_pad_bottom(hdr, 0, 0);
    lv_obj_set_style_pad_left(hdr, WATCH_SAFE_CORNER_X, 0);
    lv_obj_set_style_pad_right(hdr, WATCH_SAFE_CORNER_X, 0);
    lv_obj_remove_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);

    if (left_txt && left_txt[0] != '\0') {
        if (left_cb != NULL) {
            lv_obj_t *btn = lv_button_create(hdr);
            lv_obj_set_size(btn, 84, 44);
            lv_obj_align(btn, LV_ALIGN_LEFT_MID, -8, 0);
            lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(btn, 0, 0);
            lv_obj_set_style_shadow_width(btn, 0, 0);
            lv_obj_set_style_pad_all(btn, 0, 0);
            lv_obj_add_event_cb(btn, left_cb, LV_EVENT_CLICKED, NULL);

            lv_obj_t *lbl = lv_label_create(btn);
            lv_label_set_text(lbl, left_txt);
            lv_obj_set_style_text_color(lbl, lv_color_hex(COL_CYAN), 0);
            lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
            lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 8, 0);
        } else {
            lv_obj_t *lbl = lv_label_create(hdr);
            lv_label_set_text(lbl, left_txt);
            lv_obj_set_style_text_color(lbl, lv_color_hex(COL_SUB), 0);
            lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
            lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 0, 0);
        }
    }

    if (title && title[0] != '\0') {
        lv_obj_t *lbl_t = lv_label_create(hdr);
        lv_label_set_text(lbl_t, title);
        lv_obj_set_style_text_color(lbl_t, lv_color_hex(COL_TEXT), 0);
        lv_obj_set_style_text_font(lbl_t, &lv_font_montserrat_20, 0);
        lv_obj_align(lbl_t, LV_ALIGN_CENTER, 0, 0);
    }

    if (right_txt || out_right_lbl) {
        lv_obj_t *lbl_r = lv_label_create(hdr);
        lv_label_set_text(lbl_r, right_txt ? right_txt : "");
        lv_obj_set_style_text_color(lbl_r, lv_color_hex(COL_GREEN), 0);
        lv_obj_set_style_text_font(lbl_r, &lv_font_montserrat_16, 0);
        lv_obj_align(lbl_r, LV_ALIGN_RIGHT_MID, 0, 0);
        if (out_right_lbl) {
            *out_right_lbl = lbl_r;
        }
    }

    return hdr;
}

static inline lv_obj_t *watch_create_pill_btn(lv_obj_t *parent,
                                              const char *txt,
                                              uint32_t bg_hex,
                                              int w,
                                              int h,
                                              lv_event_cb_t cb) {
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg_hex), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_radius(btn, h / 2, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    if (cb != NULL) {
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    }

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, txt);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
    lv_obj_center(lbl);
    return btn;
}

#endif /* WATCH_THEME_H */
