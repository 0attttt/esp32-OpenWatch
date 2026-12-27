#include "ui_router.h"
#include "hw_board.h"
#include "watch_theme.h"

#include <stdio.h>
#include <string.h>

#define MAX_NOTIFS 8

typedef struct {
    char app[16];
    char title[32];
    char body[96];
} notif_item_t;

static notif_item_t s_items[MAX_NOTIFS];
static int  s_count = 0;
static bool s_seeded = false;

static lv_obj_t *s_list = NULL;
static lv_obj_t *s_overlay = NULL;

void notif_push(const char *app, const char *title, const char *body) {
    if (!app || !title || !body) return;
    if (s_count < MAX_NOTIFS) {
        for (int i = s_count; i > 0; i--) s_items[i] = s_items[i - 1];
        s_count++;
    } else {
        for (int i = MAX_NOTIFS - 1; i > 0; i--) s_items[i] = s_items[i - 1];
    }
    strncpy(s_items[0].app, app, sizeof(s_items[0].app) - 1);
    s_items[0].app[sizeof(s_items[0].app) - 1] = '\0';
    strncpy(s_items[0].title, title, sizeof(s_items[0].title) - 1);
    s_items[0].title[sizeof(s_items[0].title) - 1] = '\0';
    strncpy(s_items[0].body, body, sizeof(s_items[0].body) - 1);
    s_items[0].body[sizeof(s_items[0].body) - 1] = '\0';
}

static void seed_defaults(void) {
    if (s_seeded) return;
    s_seeded = true;
    notif_push("SYSTEM", "Battery Ready", "AXP2101 charging profile active.");
    notif_push("CALENDAR", "Standup 10:30", "Quick sync with hardware team.");
    notif_push("LINE", "Mom", "Don't forget dinner tonight!");
}

static void close_overlay(lv_event_t *e) {
    (void)e;
    if (s_overlay) {
        lv_obj_delete(s_overlay);
        s_overlay = NULL;
    }
}

static void open_detail(int idx) {
    if (idx < 0 || idx >= s_count || s_overlay) return;
    s_overlay = lv_obj_create(lv_screen_active());
    lv_obj_set_size(s_overlay, WATCH_DISP_W, WATCH_DISP_H);
    lv_obj_center(s_overlay);
    watch_style_screen(s_overlay);

    watch_create_header(s_overlay, LV_SYMBOL_CLOSE " Close", close_overlay, s_items[idx].app, NULL, NULL);

    lv_obj_t *card = lv_obj_create(s_overlay);
    lv_obj_set_size(card, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 260);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, -4);
    lv_obj_set_style_bg_color(card, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_radius(card, 24, 0);
    lv_obj_set_style_pad_all(card, 20, 0);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *lt = lv_label_create(card);
    lv_label_set_text(lt, s_items[idx].title);
    lv_obj_set_style_text_color(lt, lv_color_hex(COL_CYAN), 0);
    lv_obj_set_style_text_font(lt, &lv_font_montserrat_20, 0);
    lv_obj_align(lt, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *lb = lv_label_create(card);
    lv_label_set_text(lb, s_items[idx].body);
    lv_obj_set_width(lb, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2) - 40);
    lv_label_set_long_mode(lb, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(lb, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(lb, &lv_font_montserrat_16, 0);
    lv_obj_align(lb, LV_ALIGN_TOP_LEFT, 0, 42);

    lv_obj_t *btn_ok = watch_create_pill_btn(s_overlay, "Dismiss", COL_BLUE, 220, 52, close_overlay);
    lv_obj_align(btn_ok, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);
}

static void on_item_click(lv_event_t *e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    open_detail(idx);
}

static void on_test_call(lv_event_t *e) {
    (void)e;
    if (s_overlay) return;
    hw_motor_pulse_force(450);

    s_overlay = lv_obj_create(lv_screen_active());
    lv_obj_set_size(s_overlay, WATCH_DISP_W, WATCH_DISP_H);
    lv_obj_center(s_overlay);
    watch_style_screen(s_overlay);

    lv_obj_t *lt = lv_label_create(s_overlay);
    lv_label_set_text(lt, "INCOMING CALL");
    lv_obj_set_style_text_color(lt, lv_color_hex(COL_GREEN), 0);
    lv_obj_set_style_text_font(lt, &lv_font_montserrat_20, 0);
    lv_obj_align(lt, LV_ALIGN_TOP_MID, 0, 100);

    lv_obj_t *ln = lv_label_create(s_overlay);
    lv_label_set_text(ln, "Alex Chen");
    lv_obj_set_style_text_color(ln, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(ln, &lv_font_montserrat_32, 0);
    lv_obj_align(ln, LV_ALIGN_CENTER, 0, -28);

    lv_obj_t *btn_mute = watch_create_pill_btn(s_overlay, "Mute", COL_CARD2, 148, 56, close_overlay);
    lv_obj_align(btn_mute, LV_ALIGN_BOTTOM_LEFT, WATCH_SAFE_BTN_X, -WATCH_SAFE_BOTTOM);

    lv_obj_t *btn_dec = watch_create_pill_btn(s_overlay, "Decline", COL_RED, 148, 56, close_overlay);
    lv_obj_align(btn_dec, LV_ALIGN_BOTTOM_RIGHT, -WATCH_SAFE_BTN_X, -WATCH_SAFE_BOTTOM);
}

static void populate_list(void) {
    if (!s_list) return;
    lv_obj_clean(s_list);
    if (s_count == 0) {
        lv_obj_t *le = lv_label_create(s_list);
        lv_label_set_text(le, "No notifications");
        lv_obj_set_style_text_color(le, lv_color_hex(COL_SUB), 0);
        lv_obj_set_style_text_font(le, &lv_font_montserrat_20, 0);
        return;
    }
    for (int i = 0; i < s_count; i++) {
        lv_obj_t *card = lv_button_create(s_list);
        lv_obj_set_size(card, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2) - 4, 82);
        lv_obj_set_style_bg_color(card, lv_color_hex(COL_CARD), 0);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(card, 0, 0);
        lv_obj_set_style_radius(card, 20, 0);
        lv_obj_set_style_shadow_width(card, 0, 0);
        lv_obj_set_style_pad_all(card, 14, 0);
        lv_obj_add_event_cb(card, on_item_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *la = lv_label_create(card);
        lv_label_set_text(la, s_items[i].app);
        lv_obj_set_style_text_color(la, lv_color_hex(COL_PURPLE), 0);
        lv_obj_set_style_text_font(la, &lv_font_montserrat_14, 0);
        lv_obj_align(la, LV_ALIGN_TOP_LEFT, 0, 0);

        lv_obj_t *lt = lv_label_create(card);
        lv_label_set_text(lt, s_items[i].title);
        lv_obj_set_style_text_color(lt, lv_color_hex(COL_TEXT), 0);
        lv_obj_set_style_text_font(lt, &lv_font_montserrat_20, 0);
        lv_obj_align(lt, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    }
}

static void on_clear_all(lv_event_t *e) {
    (void)e;
    s_count = 0;
    hw_motor_pulse(15);
    populate_list();
}

static void on_back(lv_event_t *e) {
    (void)e;
    ui_navigate(SCR_WATCHFACE);
}

void scr_notifications_create(lv_obj_t *scr) {
    seed_defaults();
    watch_create_header(scr, LV_SYMBOL_LEFT " Face", on_back, "Inbox", NULL, NULL);

    s_list = lv_obj_create(scr);
    lv_obj_set_size(s_list, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 328);
    lv_obj_align(s_list, LV_ALIGN_TOP_MID, 0, 68);
    lv_obj_set_style_bg_opa(s_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_list, 0, 0);
    lv_obj_set_style_pad_all(s_list, 0, 0);
    lv_obj_set_style_pad_row(s_list, 10, 0);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);

    populate_list();

    lv_obj_t *btn_clr = watch_create_pill_btn(scr, "Clear All", COL_CARD2, 148, 52, on_clear_all);
    lv_obj_align(btn_clr, LV_ALIGN_BOTTOM_LEFT, WATCH_SAFE_BTN_X, -WATCH_SAFE_BOTTOM);

    lv_obj_t *btn_call = watch_create_pill_btn(scr, "Test Call", COL_GREEN, 148, 52, on_test_call);
    lv_obj_align(btn_call, LV_ALIGN_BOTTOM_RIGHT, -WATCH_SAFE_BTN_X, -WATCH_SAFE_BOTTOM);
}

void scr_notifications_destroy(void) {
    s_list = NULL;
    s_overlay = NULL;
}
