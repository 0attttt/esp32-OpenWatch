#include "ui_router.h"
#include "hw_board.h"
#include "net_config.h"
#include "watch_theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "esp_netif_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static lv_obj_t *s_ap_overlay   = NULL;
static lv_obj_t *s_time_overlay = NULL;
static lv_obj_t *s_lbl_sleep    = NULL;
static lv_obj_t *s_lbl_bright   = NULL;
static lv_obj_t *s_lbl_sound    = NULL;
static lv_obj_t *s_lbl_wrist    = NULL;
static lv_obj_t *s_lbl_timefmt  = NULL;

/* Time & Sync overlay state */
static hw_time_t  s_edit_t;
static bool       s_edit_24h      = true;
static lv_obj_t  *s_btn_24h       = NULL;
static lv_obj_t  *s_btn_12h       = NULL;
static lv_obj_t  *s_lbl_edit_time = NULL;
static lv_obj_t  *s_lbl_edit_date = NULL;
static lv_obj_t  *s_lbl_sync_stat = NULL;
static lv_timer_t *s_sync_tmr     = NULL;

/* Background Wi-Fi SNTP sync state (task updates volatiles, LVGL timer reads) */
typedef enum {
    SYNC_IDLE = 0,
    SYNC_CONNECTING,
    SYNC_NTP,
    SYNC_OK,
    SYNC_ERR_NO_WIFI,
    SYNC_ERR_CONN,
    SYNC_ERR_NTP
} sync_state_t;

static volatile sync_state_t s_sync_state = SYNC_IDLE;
static volatile bool         s_sync_busy  = false;

static bool is_leap_yr(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static int days_in_mo(int y, int m) {
    static const int d[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    if (m == 2 && is_leap_yr(y)) return 29;
    return d[(m - 1) % 12];
}

static void on_back(lv_event_t *e) {
    (void)e;
    if (net_webconfig_is_running()) net_webconfig_stop();
    ui_go_back();
}

static void on_cycle_bright(lv_event_t *e) {
    (void)e;
    int b = hw_get_brightness() + 25;
    if (b > 100) b = 25;
    hw_set_brightness(b);
    if (s_lbl_bright) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d%%", b);
        lv_label_set_text(s_lbl_bright, buf);
    }
}

static void on_cycle_sound(lv_event_t *e) {
    (void)e;
    bool v = hw_get_vibrate();
    bool s = hw_get_silent();
    if (v && !s) hw_set_silent(true);
    else if (s)  { hw_set_silent(false); hw_set_vibrate(false); }
    else         { hw_set_vibrate(true); hw_set_silent(false); hw_motor_pulse(20); }
    if (s_lbl_sound) {
        lv_label_set_text(s_lbl_sound, hw_get_silent() ? "Silent" : (hw_get_vibrate() ? "Vib ON" : "Off"));
    }
}

static void on_toggle_wrist(lv_event_t *e) {
    (void)e;
    watch_cfg_t cfg;
    net_cfg_get(&cfg);
    cfg.wrist_wake = !cfg.wrist_wake;
    net_cfg_save(&cfg);
    if (s_lbl_wrist) lv_label_set_text(s_lbl_wrist, cfg.wrist_wake ? "ON" : "OFF");
    hw_motor_pulse(14);
}

static void on_cycle_sleep(lv_event_t *e) {
    (void)e;
    watch_cfg_t cfg;
    net_cfg_get(&cfg);
    if (cfg.sleep_timeout_s == 15)      cfg.sleep_timeout_s = 30;
    else if (cfg.sleep_timeout_s == 30) cfg.sleep_timeout_s = 60;
    else if (cfg.sleep_timeout_s == 60) cfg.sleep_timeout_s = 0;
    else                                cfg.sleep_timeout_s = 15;
    net_cfg_save(&cfg);
    if (s_lbl_sleep) {
        char buf[16];
        if (cfg.sleep_timeout_s == 0) snprintf(buf, sizeof(buf), "Never");
        else                          snprintf(buf, sizeof(buf), "%us", cfg.sleep_timeout_s);
        lv_label_set_text(s_lbl_sleep, buf);
    }
}

/* --- Time & Sync Overlay (24H/12H + Manual RTC + Wi-Fi SNTP Sync) --- */
static void refresh_edit_labels(void) {
    char buf[32];
    if (s_lbl_edit_time) {
        if (s_edit_24h) {
            snprintf(buf, sizeof(buf), "%02u:%02u", s_edit_t.hour, s_edit_t.min);
        } else {
            unsigned h12 = s_edit_t.hour % 12U;
            if (h12 == 0) h12 = 12;
            const char *ap = (s_edit_t.hour >= 12U) ? "PM" : "AM";
            snprintf(buf, sizeof(buf), "%02u:%02u %s", h12, s_edit_t.min, ap);
        }
        lv_label_set_text(s_lbl_edit_time, buf);
    }
    if (s_lbl_edit_date) {
        snprintf(buf, sizeof(buf), "%04u-%02u-%02u", s_edit_t.year, s_edit_t.month, s_edit_t.day);
        lv_label_set_text(s_lbl_edit_date, buf);
    }
    if (s_btn_24h && s_btn_12h) {
        lv_obj_set_style_bg_color(s_btn_24h, lv_color_hex(s_edit_24h ? COL_BLUE : 0x000000), 0);
        lv_obj_set_style_bg_opa(s_btn_24h, s_edit_24h ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_color(s_btn_12h, lv_color_hex(!s_edit_24h ? COL_BLUE : 0x000000), 0);
        lv_obj_set_style_bg_opa(s_btn_12h, !s_edit_24h ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
}

static void on_set_fmt(lv_event_t *e) {
    bool use24 = ((intptr_t)lv_event_get_user_data(e)) != 0;
    s_edit_24h = use24;
    watch_cfg_t cfg;
    net_cfg_get(&cfg);
    cfg.use_24h = use24;
    net_cfg_save(&cfg);
    if (s_lbl_timefmt) {
        lv_label_set_text(s_lbl_timefmt, use24 ? "24H " LV_SYMBOL_RIGHT : "12H " LV_SYMBOL_RIGHT);
    }
    hw_motor_pulse(10);
    refresh_edit_labels();
}

static void on_time_adj(lv_event_t *e) {
    int code = (int)(intptr_t)lv_event_get_user_data(e);
    switch (code) {
        case 1: s_edit_t.hour  = (uint8_t)((s_edit_t.hour + 1) % 24); break;
        case 2: s_edit_t.hour  = (uint8_t)((s_edit_t.hour + 23) % 24); break;
        case 3: s_edit_t.min   = (uint8_t)((s_edit_t.min + 1) % 60); break;
        case 4: s_edit_t.min   = (uint8_t)((s_edit_t.min + 59) % 60); break;
        case 5: {
            int maxd = days_in_mo(s_edit_t.year, s_edit_t.month);
            s_edit_t.day = (uint8_t)((s_edit_t.day % maxd) + 1);
            break;
        }
        case 6: {
            s_edit_t.month = (uint8_t)((s_edit_t.month % 12) + 1);
            int maxd = days_in_mo(s_edit_t.year, s_edit_t.month);
            if (s_edit_t.day > maxd) s_edit_t.day = (uint8_t)maxd;
            break;
        }
        case 7: {
            s_edit_t.year = (uint16_t)(s_edit_t.year >= 2099 ? 2024 : s_edit_t.year + 1);
            int maxd = days_in_mo(s_edit_t.year, s_edit_t.month);
            if (s_edit_t.day > maxd) s_edit_t.day = (uint8_t)maxd;
            break;
        }
        default: break;
    }
    hw_motor_pulse(10);
    refresh_edit_labels();
}

static void ntp_sync_task(void *arg) {
    (void)arg;
    watch_cfg_t cfg;
    net_cfg_get(&cfg);

    if (cfg.wifi_ssid[0] == '\0') {
        s_sync_state = SYNC_ERR_NO_WIFI;
        s_sync_busy = false;
        vTaskDelete(NULL);
        return;
    }

    s_sync_state = SYNC_CONNECTING;
    if (net_wifi_sta_start(15000) != ESP_OK) {
        net_wifi_stop();
        s_sync_state = SYNC_ERR_CONN;
        s_sync_busy = false;
        vTaskDelete(NULL);
        return;
    }

    s_sync_state = SYNC_NTP;
    setenv("TZ", "ICT-7", 1); /* Asia/Bangkok UTC+7 */
    tzset();

    esp_sntp_config_t sntp_cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    esp_err_t err = esp_netif_sntp_init(&sntp_cfg);
    if (err == ESP_OK) {
        err = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(12000));
        if (err == ESP_OK) {
            time_t now = 0;
            struct tm ti;
            time(&now);
            localtime_r(&now, &ti);
            if (ti.tm_year + 1900 >= 2024) {
                hw_time_t ht;
                ht.year  = (uint16_t)(ti.tm_year + 1900);
                ht.month = (uint8_t)(ti.tm_mon + 1);
                ht.day   = (uint8_t)ti.tm_mday;
                ht.wday  = (uint8_t)ti.tm_wday;
                ht.hour  = (uint8_t)ti.tm_hour;
                ht.min   = (uint8_t)ti.tm_min;
                ht.sec   = (uint8_t)ti.tm_sec;
                hw_rtc_set(&ht);
                s_sync_state = SYNC_OK;
            } else {
                s_sync_state = SYNC_ERR_NTP;
            }
        } else {
            s_sync_state = SYNC_ERR_NTP;
        }
        esp_netif_sntp_deinit();
    } else {
        s_sync_state = SYNC_ERR_NTP;
    }

    net_wifi_stop();
    s_sync_busy = false;
    vTaskDelete(NULL);
}

static void sync_poll_cb(lv_timer_t *t) {
    (void)t;
    if (!s_lbl_sync_stat) return;
    switch (s_sync_state) {
        case SYNC_CONNECTING:
            lv_label_set_text(s_lbl_sync_stat, "Connecting Wi-Fi...");
            lv_obj_set_style_text_color(s_lbl_sync_stat, lv_color_hex(COL_CYAN), 0);
            break;
        case SYNC_NTP:
            lv_label_set_text(s_lbl_sync_stat, "Syncing NTP time...");
            lv_obj_set_style_text_color(s_lbl_sync_stat, lv_color_hex(COL_CYAN), 0);
            break;
        case SYNC_OK:
            hw_rtc_get(&s_edit_t);
            refresh_edit_labels();
            lv_label_set_text(s_lbl_sync_stat, "Synced to PCF85063 RTC!");
            lv_obj_set_style_text_color(s_lbl_sync_stat, lv_color_hex(COL_GREEN), 0);
            hw_motor_pulse(25);
            s_sync_state = SYNC_IDLE;
            break;
        case SYNC_ERR_NO_WIFI:
            lv_label_set_text(s_lbl_sync_stat, "No Wi-Fi saved (use Web Config)");
            lv_obj_set_style_text_color(s_lbl_sync_stat, lv_color_hex(COL_AMBER), 0);
            s_sync_state = SYNC_IDLE;
            break;
        case SYNC_ERR_CONN:
            lv_label_set_text(s_lbl_sync_stat, "Wi-Fi connect failed");
            lv_obj_set_style_text_color(s_lbl_sync_stat, lv_color_hex(COL_RED), 0);
            s_sync_state = SYNC_IDLE;
            break;
        case SYNC_ERR_NTP:
            lv_label_set_text(s_lbl_sync_stat, "NTP sync timeout");
            lv_obj_set_style_text_color(s_lbl_sync_stat, lv_color_hex(COL_RED), 0);
            s_sync_state = SYNC_IDLE;
            break;
        case SYNC_IDLE:
        default:
            break;
    }
}

static void on_ntp_sync_click(lv_event_t *e) {
    (void)e;
    if (s_sync_busy) return;
    s_sync_busy = true;
    s_sync_state = SYNC_CONNECTING;
    hw_motor_pulse(14);
    if (s_lbl_sync_stat) {
        lv_label_set_text(s_lbl_sync_stat, "Connecting Wi-Fi...");
        lv_obj_set_style_text_color(s_lbl_sync_stat, lv_color_hex(COL_CYAN), 0);
    }
    xTaskCreate(ntp_sync_task, "ntp_sync", 4096, NULL, 4, NULL);
}

static void on_time_cancel(lv_event_t *e) {
    (void)e;
    if (s_sync_tmr) {
        lv_timer_delete(s_sync_tmr);
        s_sync_tmr = NULL;
    }
    if (s_time_overlay) {
        lv_obj_delete(s_time_overlay);
        s_time_overlay = NULL;
    }
    s_btn_24h = s_btn_12h = NULL;
    s_lbl_edit_time = s_lbl_edit_date = s_lbl_sync_stat = NULL;
}

static void on_time_save(lv_event_t *e) {
    (void)e;
    s_edit_t.sec = 0;
    hw_rtc_set(&s_edit_t);
    hw_motor_pulse(25);
    on_time_cancel(NULL);
}

static void on_open_time_sync(lv_event_t *e) {
    (void)e;
    if (s_time_overlay) return;
    hw_rtc_get(&s_edit_t);
    watch_cfg_t cfg;
    net_cfg_get(&cfg);
    s_edit_24h = cfg.use_24h;

    s_time_overlay = lv_obj_create(lv_screen_active());
    lv_obj_set_size(s_time_overlay, WATCH_DISP_W, WATCH_DISP_H);
    lv_obj_center(s_time_overlay);
    watch_style_screen(s_time_overlay);

    watch_create_header(s_time_overlay, LV_SYMBOL_CLOSE " Back", on_time_cancel, "Time & Sync", NULL, NULL);

    /* Segmented 24-Hour / 12H AM-PM toggle */
    lv_obj_t *seg = lv_obj_create(s_time_overlay);
    lv_obj_set_size(seg, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 48);
    lv_obj_align(seg, LV_ALIGN_TOP_MID, 0, 68);
    lv_obj_set_style_bg_color(seg, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(seg, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(seg, 0, 0);
    lv_obj_set_style_radius(seg, 18, 0);
    lv_obj_set_style_pad_all(seg, 4, 0);
    lv_obj_set_flex_flow(seg, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(seg, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(seg, LV_OBJ_FLAG_SCROLLABLE);

    s_btn_24h = lv_button_create(seg);
    lv_obj_set_size(s_btn_24h, 170, 40);
    lv_obj_set_style_border_width(s_btn_24h, 0, 0);
    lv_obj_set_style_radius(s_btn_24h, 14, 0);
    lv_obj_set_style_shadow_width(s_btn_24h, 0, 0);
    lv_obj_add_event_cb(s_btn_24h, on_set_fmt, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    lv_obj_t *l24 = lv_label_create(s_btn_24h);
    lv_label_set_text(l24, "24-Hour");
    lv_obj_set_style_text_color(l24, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(l24, &lv_font_montserrat_16, 0);
    lv_obj_center(l24);

    s_btn_12h = lv_button_create(seg);
    lv_obj_set_size(s_btn_12h, 170, 40);
    lv_obj_set_style_border_width(s_btn_12h, 0, 0);
    lv_obj_set_style_radius(s_btn_12h, 14, 0);
    lv_obj_set_style_shadow_width(s_btn_12h, 0, 0);
    lv_obj_add_event_cb(s_btn_12h, on_set_fmt, LV_EVENT_CLICKED, (void *)(intptr_t)0);
    lv_obj_t *l12 = lv_label_create(s_btn_12h);
    lv_label_set_text(l12, "12H AM/PM");
    lv_obj_set_style_text_color(l12, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(l12, &lv_font_montserrat_16, 0);
    lv_obj_center(l12);

    /* Manual HH:MM card */
    lv_obj_t *tcard = lv_obj_create(s_time_overlay);
    lv_obj_set_size(tcard, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 112);
    lv_obj_align(tcard, LV_ALIGN_TOP_MID, 0, 126);
    lv_obj_set_style_bg_color(tcard, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(tcard, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(tcard, 0, 0);
    lv_obj_set_style_radius(tcard, 20, 0);
    lv_obj_set_style_pad_all(tcard, 8, 0);
    lv_obj_remove_flag(tcard, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *bhp = watch_create_pill_btn(tcard, "H+", COL_CARD2, 62, 42, NULL);
    lv_obj_align(bhp, LV_ALIGN_TOP_LEFT, 4, 2);
    lv_obj_add_event_cb(bhp, on_time_adj, LV_EVENT_CLICKED, (void *)(intptr_t)1);

    lv_obj_t *bhm = watch_create_pill_btn(tcard, "H-", COL_CARD2, 62, 42, NULL);
    lv_obj_align(bhm, LV_ALIGN_BOTTOM_LEFT, 4, -2);
    lv_obj_add_event_cb(bhm, on_time_adj, LV_EVENT_CLICKED, (void *)(intptr_t)2);

    s_lbl_edit_time = lv_label_create(tcard);
    lv_obj_set_style_text_color(s_lbl_edit_time, lv_color_hex(COL_CYAN), 0);
    lv_obj_set_style_text_font(s_lbl_edit_time, &lv_font_montserrat_28, 0);
    lv_obj_align(s_lbl_edit_time, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *bmp = watch_create_pill_btn(tcard, "M+", COL_CARD2, 62, 42, NULL);
    lv_obj_align(bmp, LV_ALIGN_TOP_RIGHT, -4, 2);
    lv_obj_add_event_cb(bmp, on_time_adj, LV_EVENT_CLICKED, (void *)(intptr_t)3);

    lv_obj_t *bmm = watch_create_pill_btn(tcard, "M-", COL_CARD2, 62, 42, NULL);
    lv_obj_align(bmm, LV_ALIGN_BOTTOM_RIGHT, -4, -2);
    lv_obj_add_event_cb(bmm, on_time_adj, LV_EVENT_CLICKED, (void *)(intptr_t)4);

    /* Manual Date card */
    lv_obj_t *dcard = lv_obj_create(s_time_overlay);
    lv_obj_set_size(dcard, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 92);
    lv_obj_align(dcard, LV_ALIGN_TOP_MID, 0, 248);
    lv_obj_set_style_bg_color(dcard, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(dcard, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(dcard, 0, 0);
    lv_obj_set_style_radius(dcard, 20, 0);
    lv_obj_set_style_pad_all(dcard, 8, 0);
    lv_obj_remove_flag(dcard, LV_OBJ_FLAG_SCROLLABLE);

    s_lbl_edit_date = lv_label_create(dcard);
    lv_obj_set_style_text_color(s_lbl_edit_date, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_lbl_edit_date, &lv_font_montserrat_20, 0);
    lv_obj_align(s_lbl_edit_date, LV_ALIGN_TOP_MID, 0, 2);

    lv_obj_t *bd = watch_create_pill_btn(dcard, "Day+", COL_CARD2, 92, 40, NULL);
    lv_obj_align(bd, LV_ALIGN_BOTTOM_LEFT, 8, 0);
    lv_obj_add_event_cb(bd, on_time_adj, LV_EVENT_CLICKED, (void *)(intptr_t)5);

    lv_obj_t *bm = watch_create_pill_btn(dcard, "Mon+", COL_CARD2, 92, 40, NULL);
    lv_obj_align(bm, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_event_cb(bm, on_time_adj, LV_EVENT_CLICKED, (void *)(intptr_t)6);

    lv_obj_t *by = watch_create_pill_btn(dcard, "Yr+", COL_CARD2, 92, 40, NULL);
    lv_obj_align(by, LV_ALIGN_BOTTOM_RIGHT, -8, 0);
    lv_obj_add_event_cb(by, on_time_adj, LV_EVENT_CLICKED, (void *)(intptr_t)7);

    /* Sync Time (Wi-Fi) button + status label */
    lv_obj_t *bsync = watch_create_pill_btn(s_time_overlay, LV_SYMBOL_REFRESH " Sync Time (Wi-Fi)",
                                            COL_BLUE, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 46,
                                            on_ntp_sync_click);
    lv_obj_align(bsync, LV_ALIGN_TOP_MID, 0, 350);

    s_lbl_sync_stat = lv_label_create(s_time_overlay);
    lv_label_set_text(s_lbl_sync_stat, "PCF85063 RTC & NVS");
    lv_obj_set_style_text_color(s_lbl_sync_stat, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(s_lbl_sync_stat, &lv_font_montserrat_14, 0);
    lv_obj_align(s_lbl_sync_stat, LV_ALIGN_TOP_MID, 0, 402);

    refresh_edit_labels();

    lv_obj_t *bsave = watch_create_pill_btn(s_time_overlay, "Save to RTC", COL_GREEN,
                                            WATCH_DISP_W - (WATCH_SAFE_BTN_X * 2), 46, on_time_save);
    lv_obj_align(bsave, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);

    s_sync_tmr = lv_timer_create(sync_poll_cb, 250, NULL);
}

static void on_open_gallery(lv_event_t *e) {
    (void)e;
    ui_navigate(SCR_GALLERY);
}

static void on_stop_ap(lv_event_t *e) {
    (void)e;
    net_webconfig_stop();
    if (s_ap_overlay) {
        lv_obj_delete(s_ap_overlay);
        s_ap_overlay = NULL;
    }
}

static void on_open_webcfg(lv_event_t *e) {
    (void)e;
    if (s_ap_overlay) return;
    net_webconfig_start();

    s_ap_overlay = lv_obj_create(lv_screen_active());
    lv_obj_set_size(s_ap_overlay, WATCH_DISP_W, WATCH_DISP_H);
    lv_obj_center(s_ap_overlay);
    watch_style_screen(s_ap_overlay);

    watch_create_header(s_ap_overlay, NULL, NULL, "Web Config AP", NULL, NULL);

    lv_obj_t *lbl_ssid = lv_label_create(s_ap_overlay);
    lv_label_set_text(lbl_ssid, "SSID: S3Watch-Setup");
    lv_obj_set_style_text_color(lbl_ssid, lv_color_hex(COL_CYAN), 0);
    lv_obj_set_style_text_font(lbl_ssid, &lv_font_montserrat_20, 0);
    lv_obj_align(lbl_ssid, LV_ALIGN_TOP_MID, 0, 68);

    lv_obj_t *qr = lv_qrcode_create(s_ap_overlay);
    lv_qrcode_set_size(qr, 196);
    lv_qrcode_set_dark_color(qr, lv_color_hex(0x000000));
    lv_qrcode_set_light_color(qr, lv_color_hex(0xFFFFFF));
    lv_qrcode_update(qr, "http://192.168.4.1", strlen("http://192.168.4.1"));
    lv_obj_set_style_border_color(qr, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(qr, 8, 0);
    lv_obj_align(qr, LV_ALIGN_CENTER, 0, 8);

    lv_obj_t *lbl_url = lv_label_create(s_ap_overlay);
    lv_label_set_text(lbl_url, "http://192.168.4.1");
    lv_obj_set_style_text_color(lbl_url, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(lbl_url, &lv_font_montserrat_16, 0);
    lv_obj_align(lbl_url, LV_ALIGN_BOTTOM_MID, 0, -98);

    lv_obj_t *btn_stop = watch_create_pill_btn(s_ap_overlay, "Stop AP", COL_RED,
                                               WATCH_DISP_W - (WATCH_SAFE_BTN_X * 2), 54, on_stop_ap);
    lv_obj_align(btn_stop, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);
}

static lv_obj_t *make_row(lv_obj_t *parent, const char *title, const char *val,
                          uint32_t accent, lv_event_cb_t cb, lv_obj_t **out_val) {
    lv_obj_t *row = lv_button_create(parent);
    lv_obj_set_size(row, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2) - 4, 56);
    lv_obj_set_style_bg_color(row, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_radius(row, 18, 0);
    lv_obj_set_style_shadow_width(row, 0, 0);
    lv_obj_set_style_pad_hor(row, 18, 0);
    if (cb) lv_obj_add_event_cb(row, cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lt = lv_label_create(row);
    lv_label_set_text(lt, title);
    lv_obj_set_style_text_color(lt, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(lt, &lv_font_montserrat_16, 0);
    lv_obj_align(lt, LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *lv = lv_label_create(row);
    lv_label_set_text(lv, val);
    lv_obj_set_style_text_color(lv, lv_color_hex(accent), 0);
    lv_obj_set_style_text_font(lv, &lv_font_montserrat_16, 0);
    lv_obj_align(lv, LV_ALIGN_RIGHT_MID, 0, 0);
    if (out_val) *out_val = lv;
    return row;
}

void scr_settings_create(lv_obj_t *scr) {
    watch_create_header(scr, LV_SYMBOL_LEFT " Apps", on_back, "Settings", NULL, NULL);

    lv_obj_t *list = lv_obj_create(scr);
    lv_obj_set_size(list, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 392);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 70);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_pad_all(list, 0, 0);
    lv_obj_set_style_pad_bottom(list, 20, 0);
    lv_obj_set_style_pad_row(list, 10, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);

    watch_cfg_t cfg;
    net_cfg_get(&cfg);

    make_row(list, "Time & Sync",
             cfg.use_24h ? "24H " LV_SYMBOL_RIGHT : "12H " LV_SYMBOL_RIGHT,
             COL_CYAN, on_open_time_sync, &s_lbl_timefmt);

    char bbuf[16];
    snprintf(bbuf, sizeof(bbuf), "%d%%", hw_get_brightness());
    make_row(list, "Display Brightness", bbuf, COL_AMBER, on_cycle_bright, &s_lbl_bright);

    make_row(list, "Sound & Motor",
             hw_get_silent() ? "Silent" : (hw_get_vibrate() ? "Vib ON" : "Off"),
             COL_GREEN, on_cycle_sound, &s_lbl_sound);

    make_row(list, "Wrist Wake", cfg.wrist_wake ? "ON" : "OFF",
             COL_CYAN, on_toggle_wrist, &s_lbl_wrist);

    char sbuf[16];
    if (cfg.sleep_timeout_s == 0) snprintf(sbuf, sizeof(sbuf), "Never");
    else                          snprintf(sbuf, sizeof(sbuf), "%us", cfg.sleep_timeout_s);
    make_row(list, "Sleep Timeout", sbuf, COL_CYAN, on_cycle_sleep, &s_lbl_sleep);

    hw_pwr_t pwr;
    hw_pwr_get(&pwr);
    char pbuf[24];
    snprintf(pbuf, sizeof(pbuf), "%d%% (%.2fV)", pwr.batt_pct, (double)pwr.batt_mv / 1000.0);
    make_row(list, "Battery Info", pbuf, COL_GREEN, NULL, NULL);

    make_row(list, "Gallery (/IMAGES)", LV_SYMBOL_RIGHT, COL_PURPLE, on_open_gallery, NULL);
    make_row(list, "Web Config AP", "QR Setup", COL_BLUE, on_open_webcfg, NULL);
}

void scr_settings_on_pause(void) {
    if (net_webconfig_is_running()) net_webconfig_stop();
}

void scr_settings_destroy(void) {
    if (s_sync_tmr) {
        lv_timer_delete(s_sync_tmr);
        s_sync_tmr = NULL;
    }
    s_ap_overlay = NULL;
    s_time_overlay = NULL;
    s_btn_24h = s_btn_12h = NULL;
    s_lbl_sleep = s_lbl_bright = s_lbl_sound = s_lbl_wrist = s_lbl_timefmt = NULL;
    s_lbl_edit_time = s_lbl_edit_date = s_lbl_sync_stat = NULL;
}
