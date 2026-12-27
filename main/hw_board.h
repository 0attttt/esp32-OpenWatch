#ifndef HW_BOARD_H
#define HW_BOARD_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t  sec;
    uint8_t  min;
    uint8_t  hour;
    uint8_t  day;
    uint8_t  wday;   /* 0=Sun .. 6=Sat */
    uint8_t  month;
    uint16_t year;
} hw_time_t;

typedef struct {
    int  batt_pct;
    int  batt_mv;
    bool charging;
    bool valid;
} hw_pwr_t;

typedef enum {
    RADIO_OFF = 0,
    RADIO_WIFI,
    RADIO_BLE
} hw_radio_mode_t;

/* Initialize GPIOs (motor/amp LOW), shared I2C sensors, and pedometer task */
esp_err_t hw_board_init(void);

/* RTC (PCF85063 @ 0x51, fallback to uptime clock) */
void hw_rtc_get(hw_time_t *out);
esp_err_t hw_rtc_set(const hw_time_t *t);

/* Power Management (AXP2101 @ 0x34) */
void hw_pwr_get(hw_pwr_t *out);

/* IMU / Software Pedometer (QMI8658 @ 0x6B) */
uint32_t hw_imu_get_steps(void);
void     hw_imu_add_steps(uint32_t delta);
void     hw_imu_reset_steps(void);
void     hw_imu_get_hourly_steps(uint16_t out[24]);
void     hw_imu_get_tilt(float *ax, float *ay);

/* Shared Steps Single Source of Truth (Goal + Midnight Rollover + 7-Day SD History) */
uint32_t hw_steps_get_goal(void);
void     hw_steps_set_goal(uint32_t goal);
int      hw_steps_get_pct(void);
void     hw_steps_get_history_7d(uint32_t out[7]);
void     hw_steps_save_sd(void);
void     hw_steps_load_sd(void);

/* Vibration Motor (GPIO18, non-blocking) */
void hw_motor_pulse(uint32_t ms);
void hw_motor_pulse_force(uint32_t ms);

/* Display brightness & user toggles */
void hw_set_brightness(int pct);
int  hw_get_brightness(void);
void hw_set_vibrate(bool en);
bool hw_get_vibrate(void);
void hw_set_silent(bool en);
bool hw_get_silent(void);

/* Single 2.4GHz Radio mutual exclusion tracker */
void            hw_set_radio_mode(hw_radio_mode_t mode);
hw_radio_mode_t hw_get_radio_mode(void);

/* MicroSD mount (SDSPI SPI3_HOST first, fallback to bsp_sdcard_mount) */
esp_err_t hw_sd_mount(void);
bool      hw_sd_is_mounted(void);

#ifdef __cplusplus
}
#endif

#endif /* HW_BOARD_H */
