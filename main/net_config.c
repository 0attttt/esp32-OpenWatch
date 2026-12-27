#include "net_config.h"
#include "hw_board.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "net_cfg";
#define NVS_NS "watchcfg"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

static watch_cfg_t        s_cfg;
static bool               s_cfg_loaded = false;
static bool               s_wifi_stack_ready = false;
static esp_netif_t       *s_netif_sta = NULL;
static esp_netif_t       *s_netif_ap  = NULL;
static EventGroupHandle_t s_wifi_ev   = NULL;
static bool               s_sta_connected = false;
static bool               s_ap_running = false;
static httpd_handle_t     s_httpd = NULL;

static void set_defaults(watch_cfg_t *c) {
    memset(c, 0, sizeof(*c));
    strncpy(c->city, "Bangkok", sizeof(c->city) - 1);
    strncpy(c->companion_ip, "192.168.1.100", sizeof(c->companion_ip) - 1);
    c->sleep_timeout_s = 30;
    c->watchface_id    = 0;
    c->use_24h         = true;
    c->steps_goal      = 8000;
    c->wrist_wake      = true;
    c->alarm_hr        = 7;
    c->alarm_min       = 0;
    c->alarm_en        = true;
}

static esp_err_t ensure_nvs(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    return err;
}

esp_err_t net_cfg_load(watch_cfg_t *out) {
    set_defaults(&s_cfg);
    esp_err_t err = ensure_nvs();
    if (err == ESP_OK) {
        nvs_handle_t h;
        if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
            size_t sz;
            sz = sizeof(s_cfg.wifi_ssid);
            nvs_get_str(h, "ssid", s_cfg.wifi_ssid, &sz);
            sz = sizeof(s_cfg.wifi_pass);
            nvs_get_str(h, "pass", s_cfg.wifi_pass, &sz);
            sz = sizeof(s_cfg.city);
            nvs_get_str(h, "city", s_cfg.city, &sz);
            sz = sizeof(s_cfg.companion_ip);
            nvs_get_str(h, "pc_ip", s_cfg.companion_ip, &sz);
            uint16_t tout = s_cfg.sleep_timeout_s;
            if (nvs_get_u16(h, "sleep_s", &tout) == ESP_OK) s_cfg.sleep_timeout_s = tout;

            uint8_t u8 = 0;
            if (nvs_get_u8(h, "wf_id", &u8) == ESP_OK && u8 < 12) s_cfg.watchface_id = u8;
            if (nvs_get_u8(h, "use_24h", &u8) == ESP_OK) s_cfg.use_24h = (u8 != 0);
            uint32_t u32 = 8000;
            if (nvs_get_u32(h, "stp_goal", &u32) == ESP_OK && u32 >= 1000 && u32 <= 20000) s_cfg.steps_goal = u32;
            if (nvs_get_u8(h, "wrist_wk", &u8) == ESP_OK) s_cfg.wrist_wake = (u8 != 0);
            if (nvs_get_u8(h, "alm_hr", &u8) == ESP_OK && u8 < 24) s_cfg.alarm_hr = u8;
            if (nvs_get_u8(h, "alm_min", &u8) == ESP_OK && u8 < 60) s_cfg.alarm_min = u8;
            if (nvs_get_u8(h, "alm_en", &u8) == ESP_OK) s_cfg.alarm_en = (u8 != 0);
            nvs_close(h);
        }
    }
    s_cfg_loaded = true;
    if (out) *out = s_cfg;
    return err;
}

esp_err_t net_cfg_save(const watch_cfg_t *cfg) {
    if (!cfg) return ESP_ERR_INVALID_ARG;
    s_cfg = *cfg;
    s_cfg_loaded = true;

    esp_err_t err = ensure_nvs();
    if (err != ESP_OK) return err;

    nvs_handle_t h;
    err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;

    nvs_set_str(h, "ssid", s_cfg.wifi_ssid);
    nvs_set_str(h, "pass", s_cfg.wifi_pass);
    nvs_set_str(h, "city", s_cfg.city);
    nvs_set_str(h, "pc_ip", s_cfg.companion_ip);
    nvs_set_u16(h, "sleep_s", s_cfg.sleep_timeout_s);
    nvs_set_u8(h, "wf_id", s_cfg.watchface_id);
    nvs_set_u8(h, "use_24h", s_cfg.use_24h ? 1 : 0);
    nvs_set_u32(h, "stp_goal", s_cfg.steps_goal);
    nvs_set_u8(h, "wrist_wk", s_cfg.wrist_wake ? 1 : 0);
    nvs_set_u8(h, "alm_hr", s_cfg.alarm_hr);
    nvs_set_u8(h, "alm_min", s_cfg.alarm_min);
    nvs_set_u8(h, "alm_en", s_cfg.alarm_en ? 1 : 0);
    err = nvs_commit(h);
    nvs_close(h);
    ESP_LOGI(TAG, "Config saved (SSID='%s', wf=%u, alm=%02u:%02u/%d)",
             s_cfg.wifi_ssid, s_cfg.watchface_id, s_cfg.alarm_hr, s_cfg.alarm_min, s_cfg.alarm_en);
    return err;
}

void net_cfg_get(watch_cfg_t *out) {
    if (!s_cfg_loaded) net_cfg_load(NULL);
    if (out) *out = s_cfg;
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_sta_connected = false;
        if (s_wifi_ev) xEventGroupSetBits(s_wifi_ev, WIFI_FAIL_BIT);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_sta_connected = true;
        if (s_wifi_ev) xEventGroupSetBits(s_wifi_ev, WIFI_CONNECTED_BIT);
    }
}

static esp_err_t ensure_wifi_stack(void) {
    if (s_wifi_stack_ready) return ESP_OK;

    esp_err_t err = ensure_nvs();
    if (err != ESP_OK) return err;

    err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;

    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;

    s_netif_sta = esp_netif_create_default_wifi_sta();
    s_netif_ap  = esp_netif_create_default_wifi_ap();

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&init_cfg);
    if (err != ESP_OK) return err;

    if (!s_wifi_ev) s_wifi_ev = xEventGroupCreate();
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL);

    s_wifi_stack_ready = true;
    return ESP_OK;
}

esp_err_t net_wifi_sta_start(uint32_t timeout_ms) {
    if (!s_cfg_loaded) net_cfg_load(NULL);
    if (s_cfg.wifi_ssid[0] == '\0') return ESP_ERR_INVALID_STATE;
    if (s_ap_running) net_webconfig_stop();

    esp_err_t err = ensure_wifi_stack();
    if (err != ESP_OK) return err;

    hw_set_radio_mode(RADIO_WIFI);
    s_sta_connected = false;
    xEventGroupClearBits(s_wifi_ev, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);

    wifi_config_t wcfg;
    memset(&wcfg, 0, sizeof(wcfg));
    strncpy((char *)wcfg.sta.ssid, s_cfg.wifi_ssid, sizeof(wcfg.sta.ssid) - 1);
    strncpy((char *)wcfg.sta.password, s_cfg.wifi_pass, sizeof(wcfg.sta.password) - 1);
    wcfg.sta.threshold.authmode = (s_cfg.wifi_pass[0] == '\0') ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;

    esp_wifi_stop();
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wcfg);
    err = esp_wifi_start();
    if (err != ESP_OK) return err;

    EventBits_t bits = xEventGroupWaitBits(s_wifi_ev,
                                           WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                           pdTRUE, pdFALSE,
                                           pdMS_TO_TICKS(timeout_ms));
    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "Wi-Fi STA connected to %s", s_cfg.wifi_ssid);
        return ESP_OK;
    }
    net_wifi_stop();
    return ESP_ERR_TIMEOUT;
}

void net_wifi_stop(void) {
    if (s_wifi_stack_ready) {
        esp_wifi_disconnect();
        esp_wifi_stop();
    }
    s_sta_connected = false;
    if (!s_ap_running) hw_set_radio_mode(RADIO_OFF);
}

bool net_wifi_is_connected(void) {
    return s_sta_connected;
}

static void url_decode(char *dst, size_t dst_sz, const char *src) {
    size_t i = 0;
    while (*src && i + 1 < dst_sz) {
        if (*src == '+') {
            dst[i++] = ' ';
            src++;
        } else if (*src == '%' && isxdigit((unsigned char)src[1]) && isxdigit((unsigned char)src[2])) {
            char hex[3] = { src[1], src[2], '\0' };
            dst[i++] = (char)strtol(hex, NULL, 16);
            src += 3;
        } else {
            dst[i++] = *src++;
        }
    }
    dst[i] = '\0';
}

static void form_get_field(const char *body, const char *key, char *out, size_t out_sz) {
    if (!body || !key || !out || out_sz == 0) return;
    size_t klen = strlen(key);
    const char *p = body;
    while ((p = strstr(p, key)) != NULL) {
        if ((p == body || *(p - 1) == '&') && p[klen] == '=') {
            const char *val = p + klen + 1;
            const char *end = strchr(val, '&');
            size_t vlen = end ? (size_t)(end - val) : strlen(val);
            char raw[128];
            if (vlen >= sizeof(raw)) vlen = sizeof(raw) - 1;
            memcpy(raw, val, vlen);
            raw[vlen] = '\0';
            url_decode(out, out_sz, raw);
            return;
        }
        p += klen;
    }
}

static esp_err_t http_get_root(httpd_req_t *req) {
    if (!s_cfg_loaded) net_cfg_load(NULL);
    char html[1536];
    snprintf(html, sizeof(html),
        "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>S3Watch Setup</title>"
        "<style>body{background:#000;color:#fff;font-family:sans-serif;padding:20px;max-width:400px;margin:auto}"
        "h2{color:#24C6FF}label{display:block;margin-top:12px;color:#8E95A2;font-size:14px}"
        "input{width:100%%;padding:12px;margin-top:4px;border-radius:10px;border:0;background:#1F242E;color:#fff;box-sizing:border-box}"
        "button{width:100%%;padding:14px;margin-top:20px;border-radius:24px;border:0;background:#2F7DFF;color:#fff;font-size:16px;font-weight:bold}</style>"
        "</head><body><h2>S3Watch Setup</h2>"
        "<form method='POST' action='/save'>"
        "<label>Wi-Fi SSID</label><input name='ssid' value='%s'>"
        "<label>Wi-Fi Password</label><input name='pass' type='password' value='%s'>"
        "<label>City</label><input name='city' value='%s'>"
        "<label>Companion PC IP</label><input name='pc_ip' value='%s'>"
        "<label>Sleep Timeout (s, 0=Never)</label><input name='sleep_s' type='number' value='%u'>"
        "<button type='submit'>Save Configuration</button></form></body></html>",
        s_cfg.wifi_ssid, s_cfg.wifi_pass, s_cfg.city, s_cfg.companion_ip, s_cfg.sleep_timeout_s);

    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t http_post_save(httpd_req_t *req) {
    char buf[384];
    int received = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (received <= 0) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty body");
    buf[received] = '\0';

    watch_cfg_t c;
    net_cfg_get(&c);
    form_get_field(buf, "ssid", c.wifi_ssid, sizeof(c.wifi_ssid));
    form_get_field(buf, "pass", c.wifi_pass, sizeof(c.wifi_pass));
    form_get_field(buf, "city", c.city, sizeof(c.city));
    form_get_field(buf, "pc_ip", c.companion_ip, sizeof(c.companion_ip));
    char sleep_str[16] = {0};
    form_get_field(buf, "sleep_s", sleep_str, sizeof(sleep_str));
    if (sleep_str[0] != '\0') {
        int val = atoi(sleep_str);
        c.sleep_timeout_s = (uint16_t)(val < 0 ? 0 : (val > 600 ? 600 : val));
    }
    net_cfg_save(&c);

    const char *resp = "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
                       "<style>body{background:#000;color:#22C55E;font-family:sans-serif;text-align:center;padding:40px}</style>"
                       "</head><body><h2>Saved!</h2><p style='color:#fff'>You can now tap Stop AP on your watch.</p></body></html>";
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, resp, HTTPD_RESP_USE_STRLEN);
}

esp_err_t net_webconfig_start(void) {
    if (s_ap_running) return ESP_OK;

    esp_err_t err = ensure_wifi_stack();
    if (err != ESP_OK) return err;

    hw_set_radio_mode(RADIO_WIFI);

    wifi_config_t ap_cfg;
    memset(&ap_cfg, 0, sizeof(ap_cfg));
    strncpy((char *)ap_cfg.ap.ssid, "S3Watch-Setup", sizeof(ap_cfg.ap.ssid) - 1);
    ap_cfg.ap.ssid_len = (uint8_t)strlen("S3Watch-Setup");
    ap_cfg.ap.channel = 1;
    ap_cfg.ap.max_connection = 4;
    ap_cfg.ap.authmode = WIFI_AUTH_OPEN;

    esp_wifi_stop();
    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &ap_cfg);
    err = esp_wifi_start();
    if (err != ESP_OK) return err;

    httpd_config_t hcfg = HTTPD_DEFAULT_CONFIG();
    hcfg.stack_size = 6144;
    hcfg.lru_purge_enable = true;

    err = httpd_start(&s_httpd, &hcfg);
    if (err != ESP_OK) {
        esp_wifi_stop();
        return err;
    }

    httpd_uri_t uri_root = { .uri = "/", .method = HTTP_GET, .handler = http_get_root };
    httpd_uri_t uri_save = { .uri = "/save", .method = HTTP_POST, .handler = http_post_save };
    httpd_register_uri_handler(s_httpd, &uri_root);
    httpd_register_uri_handler(s_httpd, &uri_save);

    s_ap_running = true;
    ESP_LOGI(TAG, "Web Config AP started: S3Watch-Setup -> http://192.168.4.1");
    return ESP_OK;
}

void net_webconfig_stop(void) {
    if (s_httpd) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
    }
    s_ap_running = false;
    if (s_wifi_stack_ready) esp_wifi_stop();
    hw_set_radio_mode(RADIO_OFF);
    ESP_LOGI(TAG, "Web Config AP stopped");
}

bool net_webconfig_is_running(void) {
    return s_ap_running;
}
