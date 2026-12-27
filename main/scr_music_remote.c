#include "ui_router.h"
#include "hw_board.h"
#include "net_config.h"
#include "watch_theme.h"

#include "esp_http_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdio.h>
#include <string.h>

static int  s_tab = 0;
static bool s_playing = false;
static int  s_vol = 65;

static lv_obj_t *s_views[2]    = { NULL, NULL };
static lv_obj_t *s_tab_btns[2] = { NULL, NULL };
static lv_obj_t *s_lbl_play    = NULL;
static lv_obj_t *s_lbl_vol     = NULL;
static lv_obj_t *s_bar_vol     = NULL;

static void send_cmd_task(void *arg) {
    char *url = (char *)arg;
    if (url && net_wifi_is_connected()) {
        esp_http_client_config_t cfg = {
            .url = url,
            .timeout_ms = 2000,
        };
        esp_http_client_handle_t c = esp_http_client_init(&cfg);
        if (c) {
            esp_http_client_perform(c);
            esp_http_client_cleanup(c);
        }
    }
    if (url) free(url);
    vTaskDelete(NULL);
}

static void send_remote_cmd(const char *path_query) {
    hw_motor_pulse(15);
    if (!net_wifi_is_connected()) return;
    watch_cfg_t cfg;
    net_cfg_get(&cfg);
    if (cfg.companion_ip[0] == '\0') return;
    char *url = malloc(128);
    if (!url) return;
    snprintf(url, 128, "http://%s:8765/%s", cfg.companion_ip, path_query);
    xTaskCreate(send_cmd_task, "rem_cmd", 4096, url, 2, NULL);
}

static void show_tab(int idx) {
    s_tab = (idx == 1) ? 1 : 0;
    for (int i = 0; i < 2; i++) {
        if (s_views[i]) {
            if (i == s_tab) lv_obj_remove_flag(s_views[i], LV_OBJ_FLAG_HIDDEN);
            else            lv_obj_add_flag(s_views[i], LV_OBJ_FLAG_HIDDEN);
        }
        if (s_tab_btns[i]) {
            lv_obj_set_style_bg_color(s_tab_btns[i],
                lv_color_hex(i == s_tab ? COL_PINK : COL_CARD2), 0);
        }
    }
}

static void on_tab_click(lv_event_t *e) {
    show_tab((int)(intptr_t)lv_event_get_user_data(e));
}

static void on_back(lv_event_t *e) {
    (void)e;
    ui_navigate(SCR_LAUNCHER);
}

static void on_play(lv_event_t *e) {
    (void)e;
    s_playing = !s_playing;
    if (s_lbl_play) lv_label_set_text(s_lbl_play, s_playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    send_remote_cmd(s_playing ? "media?cmd=play" : "media?cmd=pause");
}

static void on_prev(lv_event_t *e) { (void)e; send_remote_cmd("media?cmd=prev"); }
static void on_next(lv_event_t *e) { (void)e; send_remote_cmd("media?cmd=next"); }

static void update_vol_ui(void) {
    if (s_lbl_vol) {
        char buf[16];
        snprintf(buf, sizeof(buf), "Vol %d%%", s_vol);
        lv_label_set_text(s_lbl_vol, buf);
    }
    if (s_bar_vol) lv_bar_set_value(s_bar_vol, s_vol, LV_ANIM_OFF);
}

static void on_vol_dn(lv_event_t *e) {
    (void)e;
    s_vol -= 10;
    if (s_vol < 0) s_vol = 0;
    update_vol_ui();
    send_remote_cmd("media?cmd=voldown");
}

static void on_vol_up(lv_event_t *e) {
    (void)e;
    s_vol += 10;
    if (s_vol > 100) s_vol = 100;
    update_vol_ui();
    send_remote_cmd("media?cmd=volup");
}

static void on_dpad(lv_event_t *e) {
    const char *key = (const char *)lv_event_get_user_data(e);
    if (!key) return;
    char q[48];
    snprintf(q, sizeof(q), "remote?key=%s", key);
    send_remote_cmd(q);
}

static lv_obj_t *make_round_btn(lv_obj_t *parent, const char *txt, int sz, uint32_t bg, lv_event_cb_t cb, void *ud) {
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, sz, sz);
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, ud);

    lv_obj_t *l = lv_label_create(btn);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_color(l, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
    lv_obj_center(l);
    return btn;
}

void scr_music_remote_create(lv_obj_t *scr) {
    watch_create_header(scr, LV_SYMBOL_LEFT " Apps", on_back, "Media", NULL, NULL);

    lv_obj_t *bar = lv_obj_create(scr);
    lv_obj_set_size(bar, 280, 46);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 68);
    lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    static const char *tnames[2] = { "Music", "PC Remote" };
    for (int i = 0; i < 2; i++) {
        lv_obj_t *b = lv_button_create(bar);
        lv_obj_set_size(b, 132, 44);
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

    /* === Tab 0: Music === */
    s_views[0] = lv_obj_create(scr);
    lv_obj_set_size(s_views[0], WATCH_DISP_W, WATCH_DISP_H - 122);
    lv_obj_align(s_views[0], LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(s_views[0], LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_views[0], 0, 0);
    lv_obj_set_style_pad_all(s_views[0], 0, 0);
    lv_obj_remove_flag(s_views[0], LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *card = lv_obj_create(s_views[0]);
    lv_obj_set_size(card, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 116);
    lv_obj_align(card, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_set_style_bg_color(card, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_radius(card, 24, 0);
    lv_obj_set_style_pad_all(card, 18, 0);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *lt = lv_label_create(card);
    lv_label_set_text(lt, "NOW PLAYING");
    lv_obj_set_style_text_color(lt, lv_color_hex(COL_PINK), 0);
    lv_obj_set_style_text_font(lt, &lv_font_montserrat_14, 0);
    lv_obj_align(lt, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *lsong = lv_label_create(card);
    lv_label_set_text(lsong, "Companion Media");
    lv_obj_set_style_text_color(lsong, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(lsong, &lv_font_montserrat_20, 0);
    lv_obj_align(lsong, LV_ALIGN_LEFT_MID, 0, 8);

    lv_obj_t *lart = lv_label_create(card);
    lv_label_set_text(lart, "Connect Wi-Fi to control PC");
    lv_obj_set_style_text_color(lart, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(lart, &lv_font_montserrat_14, 0);
    lv_obj_align(lart, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    /* Transport controls */
    lv_obj_t *ctrl = lv_obj_create(s_views[0]);
    lv_obj_set_size(ctrl, 280, 96);
    lv_obj_align(ctrl, LV_ALIGN_TOP_MID, 0, 148);
    lv_obj_set_style_bg_opa(ctrl, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ctrl, 0, 0);
    lv_obj_set_style_pad_all(ctrl, 0, 0);
    lv_obj_set_flex_flow(ctrl, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ctrl, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(ctrl, LV_OBJ_FLAG_SCROLLABLE);

    make_round_btn(ctrl, LV_SYMBOL_PREV, 68, COL_CARD2, on_prev, NULL);
    lv_obj_t *bplay = make_round_btn(ctrl, s_playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY, 86, COL_PINK, on_play, NULL);
    s_lbl_play = lv_obj_get_child(bplay, 0);
    make_round_btn(ctrl, LV_SYMBOL_NEXT, 68, COL_CARD2, on_next, NULL);

    /* Volume bar */
    lv_obj_t *vrow = lv_obj_create(s_views[0]);
    lv_obj_set_size(vrow, WATCH_DISP_W - (WATCH_SAFE_BTN_X * 2), 62);
    lv_obj_align(vrow, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);
    lv_obj_set_style_bg_opa(vrow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(vrow, 0, 0);
    lv_obj_set_style_pad_all(vrow, 0, 0);
    lv_obj_remove_flag(vrow, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *b_dn = make_round_btn(vrow, "-", 50, COL_CARD2, on_vol_dn, NULL);
    lv_obj_align(b_dn, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *b_up = make_round_btn(vrow, "+", 50, COL_CARD2, on_vol_up, NULL);
    lv_obj_align(b_up, LV_ALIGN_RIGHT_MID, 0, 0);

    s_bar_vol = lv_bar_create(vrow);
    lv_obj_set_size(s_bar_vol, 184, 12);
    lv_obj_align(s_bar_vol, LV_ALIGN_CENTER, 0, 10);
    lv_bar_set_range(s_bar_vol, 0, 100);
    lv_obj_set_style_bg_color(s_bar_vol, lv_color_hex(COL_CARD2), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_bar_vol, lv_color_hex(COL_PINK), LV_PART_INDICATOR);

    s_lbl_vol = lv_label_create(vrow);
    lv_obj_set_style_text_color(s_lbl_vol, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(s_lbl_vol, &lv_font_montserrat_14, 0);
    lv_obj_align(s_lbl_vol, LV_ALIGN_CENTER, 0, -12);
    update_vol_ui();

    /* === Tab 1: PC Remote 3x3 D-Pad === */
    s_views[1] = lv_obj_create(scr);
    lv_obj_set_size(s_views[1], WATCH_DISP_W, WATCH_DISP_H - 122);
    lv_obj_align(s_views[1], LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(s_views[1], LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_views[1], 0, 0);
    lv_obj_set_style_pad_all(s_views[1], 0, 0);
    lv_obj_remove_flag(s_views[1], LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *dpad = lv_obj_create(s_views[1]);
    lv_obj_set_size(dpad, 260, 260);
    lv_obj_align(dpad, LV_ALIGN_CENTER, 0, -12);
    lv_obj_set_style_bg_opa(dpad, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(dpad, 0, 0);
    lv_obj_set_style_pad_all(dpad, 0, 0);
    lv_obj_remove_flag(dpad, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *b_u = make_round_btn(dpad, LV_SYMBOL_UP,    76, COL_CARD2, on_dpad, (void *)"up");
    lv_obj_align(b_u, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_t *b_d = make_round_btn(dpad, LV_SYMBOL_DOWN,  76, COL_CARD2, on_dpad, (void *)"down");
    lv_obj_align(b_d, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_t *b_l = make_round_btn(dpad, LV_SYMBOL_LEFT,  76, COL_CARD2, on_dpad, (void *)"left");
    lv_obj_align(b_l, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *b_r = make_round_btn(dpad, LV_SYMBOL_RIGHT, 76, COL_CARD2, on_dpad, (void *)"right");
    lv_obj_align(b_r, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_t *b_ok = make_round_btn(dpad, "OK",           82, COL_BLUE,  on_dpad, (void *)"enter");
    lv_obj_center(b_ok);

    lv_obj_t *lbl_hint = lv_label_create(s_views[1]);
    lv_label_set_text(lbl_hint, "HTTP -> Companion PC :8765");
    lv_obj_set_style_text_color(lbl_hint, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(lbl_hint, &lv_font_montserrat_14, 0);
    lv_obj_align(lbl_hint, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);

    show_tab(s_tab);
}

void scr_music_remote_destroy(void) {
    s_views[0] = s_views[1] = NULL;
    s_tab_btns[0] = s_tab_btns[1] = NULL;
    s_lbl_play = NULL;
    s_lbl_vol = NULL;
    s_bar_vol = NULL;
}
