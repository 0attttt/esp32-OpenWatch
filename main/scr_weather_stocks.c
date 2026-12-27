#include "ui_router.h"
#include "hw_board.h"
#include "net_config.h"
#include "watch_theme.h"

#include "cJSON.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdio.h>
#include <string.h>

static const char *TAG = "weather";

static int  s_tab = 0;
static bool s_fetching = false;
static bool s_dirty = false;

/* Cached weather & markets data */
static float s_temp_c = 30.0f;
static int   s_humid  = 64;
static float s_wind   = 11.2f;
static char  s_status[48] = "Cached (Offline)";
static char  s_btc[24]    = "$98,420";
static char  s_aapl[24]   = "$234.10";
static char  s_nvda[24]   = "$142.85";

static lv_timer_t *s_poll_timer = NULL;
static lv_obj_t   *s_views[2]   = { NULL, NULL };
static lv_obj_t   *s_tab_btns[2]= { NULL, NULL };
static lv_obj_t   *s_lbl_temp   = NULL;
static lv_obj_t   *s_lbl_city   = NULL;
static lv_obj_t   *s_lbl_wind   = NULL;
static lv_obj_t   *s_lbl_hum    = NULL;
static lv_obj_t   *s_lbl_stat   = NULL;
static lv_obj_t   *s_lbl_btc    = NULL;
static lv_obj_t   *s_lbl_aapl   = NULL;
static lv_obj_t   *s_lbl_nvda   = NULL;
static lv_obj_t   *s_lbl_mstat  = NULL;

static char s_http_buf[1024];
static int  s_http_len = 0;

static esp_err_t http_ev_handler(esp_http_client_event_t *evt) {
    if (evt->event_id == HTTP_EVENT_ON_DATA && evt->data && evt->data_len > 0) {
        int space = (int)sizeof(s_http_buf) - 1 - s_http_len;
        if (space > 0) {
            int copy = evt->data_len < space ? evt->data_len : space;
            memcpy(s_http_buf + s_http_len, evt->data, (size_t)copy);
            s_http_len += copy;
            s_http_buf[s_http_len] = '\0';
        }
    }
    return ESP_OK;
}

static bool http_get_json(const char *url) {
    s_http_len = 0;
    s_http_buf[0] = '\0';
    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = 5000,
        .event_handler = http_ev_handler,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return false;
    esp_err_t err = esp_http_client_perform(client);
    int code = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    return (err == ESP_OK && code == 200 && s_http_len > 2);
}

static void fetch_task(void *arg) {
    (void)arg;
    watch_cfg_t cfg;
    net_cfg_get(&cfg);

    if (cfg.wifi_ssid[0] == '\0') {
        snprintf(s_status, sizeof(s_status), "No Wi-Fi SSID (Settings)");
        s_fetching = false;
        s_dirty = true;
        vTaskDelete(NULL);
        return;
    }

    snprintf(s_status, sizeof(s_status), "Connecting Wi-Fi...");
    s_dirty = true;

    if (net_wifi_sta_start(9000) != ESP_OK) {
        snprintf(s_status, sizeof(s_status), "Wi-Fi failed (Cached)");
        s_fetching = false;
        s_dirty = true;
        vTaskDelete(NULL);
        return;
    }

    /* 1. Open-Meteo plain HTTP for Bangkok / configured city */
    const char *w_url = "http://api.open-meteo.com/v1/forecast?latitude=13.75&longitude=100.50"
                        "&current=temperature_2m,relative_humidity_2m,wind_speed_10m";
    bool ok_w = false;
    if (http_get_json(w_url)) {
        cJSON *root = cJSON_Parse(s_http_buf);
        if (root) {
            cJSON *cur = cJSON_GetObjectItem(root, "current");
            if (cur) {
                cJSON *t = cJSON_GetObjectItem(cur, "temperature_2m");
                cJSON *h = cJSON_GetObjectItem(cur, "relative_humidity_2m");
                cJSON *w = cJSON_GetObjectItem(cur, "wind_speed_10m");
                if (cJSON_IsNumber(t)) s_temp_c = (float)t->valuedouble;
                if (cJSON_IsNumber(h)) s_humid  = h->valueint;
                if (cJSON_IsNumber(w)) s_wind   = (float)w->valuedouble;
                ok_w = true;
            }
            cJSON_Delete(root);
        }
    }

    /* 2. Companion PC Markets JSON (optional) */
    if (cfg.companion_ip[0] != '\0') {
        char m_url[96];
        snprintf(m_url, sizeof(m_url), "http://%s:8765/markets", cfg.companion_ip);
        if (http_get_json(m_url)) {
            cJSON *root = cJSON_Parse(s_http_buf);
            if (root) {
                cJSON *j_btc  = cJSON_GetObjectItem(root, "BTC");
                cJSON *j_aapl = cJSON_GetObjectItem(root, "AAPL");
                cJSON *j_nvda = cJSON_GetObjectItem(root, "NVDA");
                if (cJSON_IsString(j_btc))  snprintf(s_btc, sizeof(s_btc), "%s", j_btc->valuestring);
                if (cJSON_IsString(j_aapl)) snprintf(s_aapl, sizeof(s_aapl), "%s", j_aapl->valuestring);
                if (cJSON_IsString(j_nvda)) snprintf(s_nvda, sizeof(s_nvda), "%s", j_nvda->valuestring);
                cJSON_Delete(root);
            }
        }
    }

    /* Immediately disconnect Wi-Fi to save battery & obey single 2.4GHz rule */
    net_wifi_stop();
    ESP_LOGI(TAG, "On-demand fetch done (weather=%d)", ok_w);
    snprintf(s_status, sizeof(s_status), ok_w ? "Live Updated" : "Offline (Cached)");
    s_fetching = false;
    s_dirty = true;
    vTaskDelete(NULL);
}

static void refresh_widgets(void) {
    watch_cfg_t cfg;
    net_cfg_get(&cfg);
    char buf[32];

    if (s_lbl_city) lv_label_set_text(s_lbl_city, cfg.city[0] ? cfg.city : "Bangkok");
    if (s_lbl_temp) {
        snprintf(buf, sizeof(buf), "%.0f C", s_temp_c);
        lv_label_set_text(s_lbl_temp, buf);
    }
    if (s_lbl_wind) {
        snprintf(buf, sizeof(buf), "%.1f km/h", s_wind);
        lv_label_set_text(s_lbl_wind, buf);
    }
    if (s_lbl_hum) {
        snprintf(buf, sizeof(buf), "%d%%", s_humid);
        lv_label_set_text(s_lbl_hum, buf);
    }
    if (s_lbl_stat)  lv_label_set_text(s_lbl_stat, s_status);
    if (s_lbl_mstat) lv_label_set_text(s_lbl_mstat, s_status);
    if (s_lbl_btc)   lv_label_set_text(s_lbl_btc, s_btc);
    if (s_lbl_aapl)  lv_label_set_text(s_lbl_aapl, s_aapl);
    if (s_lbl_nvda)  lv_label_set_text(s_lbl_nvda, s_nvda);
}

static void poll_cb(lv_timer_t *t) {
    (void)t;
    if (s_dirty) {
        s_dirty = false;
        refresh_widgets();
    }
}

static void on_refresh_click(lv_event_t *e) {
    (void)e;
    if (s_fetching) return;
    hw_motor_pulse(18);
    s_fetching = true;
    snprintf(s_status, sizeof(s_status), "Starting fetch...");
    refresh_widgets();
    xTaskCreate(fetch_task, "wf_fetch", 6144, NULL, 3, NULL);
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
                lv_color_hex(i == s_tab ? COL_CYAN : COL_CARD2), 0);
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

static lv_obj_t *make_metric_tile(lv_obj_t *parent, const char *title, uint32_t bg, lv_obj_t **out_val) {
    lv_obj_t *tile = lv_obj_create(parent);
    lv_obj_set_size(tile, 170, 96);
    lv_obj_set_style_bg_color(tile, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(tile, 0, 0);
    lv_obj_set_style_radius(tile, 22, 0);
    lv_obj_set_style_pad_all(tile, 14, 0);
    lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *lt = lv_label_create(tile);
    lv_label_set_text(lt, title);
    lv_obj_set_style_text_color(lt, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(lt, &lv_font_montserrat_14, 0);
    lv_obj_align(lt, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *lv = lv_label_create(tile);
    lv_label_set_text(lv, "--");
    lv_obj_set_style_text_color(lv, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(lv, &lv_font_montserrat_28, 0);
    lv_obj_align(lv, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    if (out_val) *out_val = lv;
    return tile;
}

static void make_ticker_row(lv_obj_t *parent, const char *sym, const char *name,
                            uint32_t accent, lv_obj_t **out_price) {
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_size(row, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 74);
    lv_obj_set_style_bg_color(row, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_radius(row, 20, 0);
    lv_obj_set_style_pad_hor(row, 18, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *ls = lv_label_create(row);
    lv_label_set_text(ls, sym);
    lv_obj_set_style_text_color(ls, lv_color_hex(accent), 0);
    lv_obj_set_style_text_font(ls, &lv_font_montserrat_20, 0);
    lv_obj_align(ls, LV_ALIGN_LEFT_MID, 0, -10);

    lv_obj_t *ln = lv_label_create(row);
    lv_label_set_text(ln, name);
    lv_obj_set_style_text_color(ln, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(ln, &lv_font_montserrat_14, 0);
    lv_obj_align(ln, LV_ALIGN_LEFT_MID, 0, 14);

    lv_obj_t *lp = lv_label_create(row);
    lv_label_set_text(lp, "--");
    lv_obj_set_style_text_color(lp, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(lp, &lv_font_montserrat_20, 0);
    lv_obj_align(lp, LV_ALIGN_RIGHT_MID, 0, 0);
    if (out_price) *out_price = lp;
}

void scr_weather_stocks_create(lv_obj_t *scr) {
    watch_create_header(scr, LV_SYMBOL_LEFT " Apps", on_back, "Info", NULL, NULL);

    lv_obj_t *bar = lv_obj_create(scr);
    lv_obj_set_size(bar, 280, 46);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 68);
    lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    static const char *tnames[2] = { "Weather", "Markets" };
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

    /* === Weather View === */
    s_views[0] = lv_obj_create(scr);
    lv_obj_set_size(s_views[0], WATCH_DISP_W, WATCH_DISP_H - 122);
    lv_obj_align(s_views[0], LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(s_views[0], LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_views[0], 0, 0);
    lv_obj_set_style_pad_all(s_views[0], 0, 0);
    lv_obj_remove_flag(s_views[0], LV_OBJ_FLAG_SCROLLABLE);

    s_lbl_city = lv_label_create(s_views[0]);
    lv_obj_set_style_text_color(s_lbl_city, lv_color_hex(COL_CYAN), 0);
    lv_obj_set_style_text_font(s_lbl_city, &lv_font_montserrat_20, 0);
    lv_obj_align(s_lbl_city, LV_ALIGN_TOP_MID, 0, 14);

    s_lbl_temp = lv_label_create(s_views[0]);
    lv_obj_set_style_text_color(s_lbl_temp, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_lbl_temp, &lv_font_montserrat_48, 0);
    lv_obj_align(s_lbl_temp, LV_ALIGN_TOP_MID, 0, 44);

    s_lbl_stat = lv_label_create(s_views[0]);
    lv_obj_set_style_text_color(s_lbl_stat, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(s_lbl_stat, &lv_font_montserrat_14, 0);
    lv_obj_align(s_lbl_stat, LV_ALIGN_TOP_MID, 0, 106);

    lv_obj_t *row_t = lv_obj_create(s_views[0]);
    lv_obj_set_size(row_t, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 100);
    lv_obj_align(row_t, LV_ALIGN_TOP_MID, 0, 140);
    lv_obj_set_style_bg_opa(row_t, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row_t, 0, 0);
    lv_obj_set_style_pad_all(row_t, 0, 0);
    lv_obj_set_flex_flow(row_t, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row_t, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(row_t, LV_OBJ_FLAG_SCROLLABLE);

    make_metric_tile(row_t, "WIND",     COL_BLUE,  &s_lbl_wind);
    make_metric_tile(row_t, "HUMIDITY", COL_AMBER, &s_lbl_hum);

    lv_obj_t *btn_ref = watch_create_pill_btn(s_views[0], "Refresh (Wi-Fi)", COL_BLUE,
                                              WATCH_DISP_W - (WATCH_SAFE_BTN_X * 2), 54,
                                              on_refresh_click);
    lv_obj_align(btn_ref, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);

    /* === Markets View === */
    s_views[1] = lv_obj_create(scr);
    lv_obj_set_size(s_views[1], WATCH_DISP_W, WATCH_DISP_H - 122);
    lv_obj_align(s_views[1], LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(s_views[1], LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_views[1], 0, 0);
    lv_obj_set_style_pad_all(s_views[1], 0, 0);
    lv_obj_remove_flag(s_views[1], LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *col = lv_obj_create(s_views[1]);
    lv_obj_set_size(col, WATCH_DISP_W - (WATCH_SAFE_BODY_X * 2), 252);
    lv_obj_align(col, LV_ALIGN_TOP_MID, 0, 12);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_set_style_pad_all(col, 0, 0);
    lv_obj_set_style_pad_row(col, 10, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(col, LV_OBJ_FLAG_SCROLLABLE);

    make_ticker_row(col, "BTC",  "Bitcoin USD", COL_ORANGE, &s_lbl_btc);
    make_ticker_row(col, "AAPL", "Apple Inc.",  COL_CYAN,   &s_lbl_aapl);
    make_ticker_row(col, "NVDA", "NVIDIA Corp", COL_GREEN,  &s_lbl_nvda);

    s_lbl_mstat = lv_label_create(s_views[1]);
    lv_obj_set_style_text_color(s_lbl_mstat, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(s_lbl_mstat, &lv_font_montserrat_14, 0);
    lv_obj_align(s_lbl_mstat, LV_ALIGN_TOP_MID, 0, 272);

    lv_obj_t *btn_mref = watch_create_pill_btn(s_views[1], "Refresh (Wi-Fi)", COL_GREEN,
                                               WATCH_DISP_W - (WATCH_SAFE_BTN_X * 2), 54,
                                               on_refresh_click);
    lv_obj_align(btn_mref, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);

    refresh_widgets();
    show_tab(s_tab);
    s_poll_timer = lv_timer_create(poll_cb, 400, NULL);
}

void scr_weather_stocks_destroy(void) {
    if (s_poll_timer) {
        lv_timer_delete(s_poll_timer);
        s_poll_timer = NULL;
    }
    s_views[0] = s_views[1] = NULL;
    s_tab_btns[0] = s_tab_btns[1] = NULL;
    s_lbl_temp = s_lbl_city = s_lbl_wind = s_lbl_hum = s_lbl_stat = NULL;
    s_lbl_btc = s_lbl_aapl = s_lbl_nvda = s_lbl_mstat = NULL;
}
