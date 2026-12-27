#include "ui_router.h"
#include "hw_board.h"
#include "watch_theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char     s_disp[24] = "0";
static double   s_acc      = 0.0;
static char     s_op       = 0;
static bool     s_new_num  = true;
static lv_obj_t *s_lbl_disp = NULL;

static void update_disp(void) {
    if (s_lbl_disp) {
        lv_label_set_text(s_lbl_disp, s_disp);
    }
}

static void fmt_result(double val) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%.6g", val);
    strncpy(s_disp, buf, sizeof(s_disp) - 1);
    s_disp[sizeof(s_disp) - 1] = '\0';
}

static void apply_pending_op(double rhs) {
    switch (s_op) {
        case '+': s_acc = s_acc + rhs; break;
        case '-': s_acc = s_acc - rhs; break;
        case '*': s_acc = s_acc * rhs; break;
        case '/': s_acc = (rhs != 0.0) ? (s_acc / rhs) : 0.0; break;
        default:  s_acc = rhs; break;
    }
    fmt_result(s_acc);
}

static void on_key(lv_event_t *e) {
    const char *k = (const char *)lv_event_get_user_data(e);
    if (!k) return;
    hw_motor_pulse(12);

    if (strcmp(k, "C") == 0) {
        strcpy(s_disp, "0");
        s_acc = 0.0;
        s_op = 0;
        s_new_num = true;
    } else if (strcmp(k, "<-") == 0) {
        size_t len = strlen(s_disp);
        if (len > 1 && !s_new_num) {
            s_disp[len - 1] = '\0';
        } else {
            strcpy(s_disp, "0");
            s_new_num = true;
        }
    } else if (strcmp(k, "%") == 0) {
        double v = atof(s_disp) * 0.01;
        fmt_result(v);
        s_new_num = true;
    } else if (strcmp(k, "+") == 0 || strcmp(k, "-") == 0 ||
               strcmp(k, "*") == 0 || strcmp(k, "/") == 0) {
        double cur = atof(s_disp);
        if (s_op != 0 && !s_new_num) {
            apply_pending_op(cur);
        } else {
            s_acc = cur;
        }
        s_op = k[0];
        s_new_num = true;
    } else if (strcmp(k, "=") == 0) {
        if (s_op != 0) {
            apply_pending_op(atof(s_disp));
            s_op = 0;
            s_new_num = true;
        }
    } else if (strcmp(k, ".") == 0) {
        if (s_new_num) {
            strcpy(s_disp, "0.");
            s_new_num = false;
        } else if (!strchr(s_disp, '.') && strlen(s_disp) < 12) {
            strcat(s_disp, ".");
        }
    } else {
        /* Digit */
        if (s_new_num || strcmp(s_disp, "0") == 0) {
            s_disp[0] = k[0];
            s_disp[1] = '\0';
            s_new_num = false;
        } else if (strlen(s_disp) < 12) {
            size_t len = strlen(s_disp);
            s_disp[len] = k[0];
            s_disp[len + 1] = '\0';
        }
    }

    update_disp();
}

static void on_back(lv_event_t *e) {
    (void)e;
    ui_navigate(SCR_LAUNCHER);
}

static lv_obj_t *make_key(lv_obj_t *parent, const char *txt, uint32_t bg, int w, int h) {
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_radius(btn, 18, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_add_event_cb(btn, on_key, LV_EVENT_CLICKED, (void *)txt);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, txt);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
    lv_obj_center(lbl);
    return btn;
}

void scr_calculator_create(lv_obj_t *scr) {
    watch_create_header(scr, LV_SYMBOL_LEFT " Apps", on_back, "Calc", NULL, NULL);

    /* Display box */
    lv_obj_t *dbox = lv_obj_create(scr);
    lv_obj_set_size(dbox, WATCH_DISP_W - 56, 72);
    lv_obj_align(dbox, LV_ALIGN_TOP_MID, 0, 68);
    lv_obj_set_style_bg_color(dbox, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(dbox, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(dbox, 0, 0);
    lv_obj_set_style_radius(dbox, 20, 0);
    lv_obj_set_style_pad_hor(dbox, 18, 0);
    lv_obj_remove_flag(dbox, LV_OBJ_FLAG_SCROLLABLE);

    s_lbl_disp = lv_label_create(dbox);
    lv_label_set_text(s_lbl_disp, s_disp);
    lv_obj_set_style_text_color(s_lbl_disp, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_lbl_disp, &lv_font_montserrat_32, 0);
    lv_obj_align(s_lbl_disp, LV_ALIGN_RIGHT_MID, 0, 0);

    /* 5-row keypad with safe-zone padding: pad_bottom=32, pad_hor=28 */
    lv_obj_t *pad = lv_obj_create(scr);
    lv_obj_set_size(pad, WATCH_DISP_W, 354);
    lv_obj_align(pad, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(pad, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pad, 0, 0);
    lv_obj_set_style_pad_left(pad, 28, 0);
    lv_obj_set_style_pad_right(pad, 28, 0);
    lv_obj_set_style_pad_top(pad, 8, 0);
    lv_obj_set_style_pad_bottom(pad, 32, 0);
    lv_obj_set_style_pad_row(pad, 8, 0);
    lv_obj_set_style_pad_column(pad, 8, 0);
    lv_obj_set_flex_flow(pad, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(pad, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_remove_flag(pad, LV_OBJ_FLAG_SCROLLABLE);

    const int kw = 82;
    const int kh = 56;

    make_key(pad, "C",  COL_RED,    kw, kh);
    make_key(pad, "<-", COL_CARD2,  kw, kh);
    make_key(pad, "%",  COL_CARD2,  kw, kh);
    make_key(pad, "/",  COL_ORANGE, kw, kh);

    make_key(pad, "7",  COL_CARD,   kw, kh);
    make_key(pad, "8",  COL_CARD,   kw, kh);
    make_key(pad, "9",  COL_CARD,   kw, kh);
    make_key(pad, "*",  COL_ORANGE, kw, kh);

    make_key(pad, "4",  COL_CARD,   kw, kh);
    make_key(pad, "5",  COL_CARD,   kw, kh);
    make_key(pad, "6",  COL_CARD,   kw, kh);
    make_key(pad, "-",  COL_ORANGE, kw, kh);

    make_key(pad, "1",  COL_CARD,   kw, kh);
    make_key(pad, "2",  COL_CARD,   kw, kh);
    make_key(pad, "3",  COL_CARD,   kw, kh);
    make_key(pad, "+",  COL_ORANGE, kw, kh);

    make_key(pad, "0",  COL_CARD,   kw * 2 + 8, kh);
    make_key(pad, ".",  COL_CARD,   kw, kh);
    make_key(pad, "=",  COL_GREEN,  kw, kh);
}

void scr_calculator_destroy(void) {
    s_lbl_disp = NULL;
}
