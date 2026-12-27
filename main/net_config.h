#ifndef NET_CONFIG_H
#define NET_CONFIG_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char     wifi_ssid[33];
    char     wifi_pass[65];
    char     city[33];
    char     companion_ip[40];
    uint16_t sleep_timeout_s; /* 15, 30, 60, or 0 (Never) */
    uint8_t  watchface_id;    /* 0..11 (12 watchfaces) */
    bool     use_24h;         /* true=24H, false=12H AM/PM */
    uint32_t steps_goal;      /* 1000..12000 daily goal */
    bool     wrist_wake;      /* QMI8658 tilt wake */
    uint8_t  alarm_hr;        /* 0..23 */
    uint8_t  alarm_min;       /* 0..59 */
    bool     alarm_en;
} watch_cfg_t;

/* NVS persistent config */
esp_err_t net_cfg_load(watch_cfg_t *out);
esp_err_t net_cfg_save(const watch_cfg_t *cfg);
void      net_cfg_get(watch_cfg_t *out);

/* On-Demand Wi-Fi Station (auto-enforces single 2.4GHz radio policy) */
esp_err_t net_wifi_sta_start(uint32_t timeout_ms);
void      net_wifi_stop(void);
bool      net_wifi_is_connected(void);

/* Web Config SoftAP ("S3Watch-Setup", open AP, http://192.168.4.1) */
esp_err_t net_webconfig_start(void);
void      net_webconfig_stop(void);
bool      net_webconfig_is_running(void);

#ifdef __cplusplus
}
#endif

#endif /* NET_CONFIG_H */
