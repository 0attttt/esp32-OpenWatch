#include "hw_board.h"

#include <math.h>
#include <string.h>

#include "bsp/display.h"
#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "esp32_board_pins.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "sdmmc_cmd.h"

static const char *TAG = "hw_board";

/* I2C Handles (ESP-IDF v5.5 new i2c_master API) */
static i2c_master_dev_handle_t s_dev_rtc = NULL;
static i2c_master_dev_handle_t s_dev_pmu = NULL;
static i2c_master_dev_handle_t s_dev_imu = NULL;

/* Runtime state */
static int             s_brightness  = 85;
static bool            s_vibrate     = true;
static bool            s_silent      = false;
static hw_radio_mode_t s_radio_mode  = RADIO_OFF;
static bool            s_sd_mounted  = false;

/* Software pedometer state */
static volatile uint32_t s_step_count = 0;
static uint16_t          s_hourly_steps[24];
static volatile float    s_tilt_x = 0.0f;
static volatile float    s_tilt_y = 0.0f;

/* Motor non-blocking pulse timer */
static TimerHandle_t s_motor_timer = NULL;

/* Fallback uptime clock base */
static int64_t s_fallback_start_us = 0;

/* --- Helpers --- */
static uint8_t bcd_to_dec(uint8_t v) {
    return (uint8_t)(((v >> 4) * 10) + (v & 0x0F));
}

static uint8_t dec_to_bcd(uint8_t v) {
    return (uint8_t)(((v / 10) << 4) | (v % 10));
}

static esp_err_t i2c_read_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *buf, size_t len) {
    if (!dev || !buf || len == 0) return ESP_ERR_INVALID_ARG;
    return i2c_master_transmit_receive(dev, &reg, 1, buf, len, 50);
}

static esp_err_t i2c_write_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t val) {
    if (!dev) return ESP_ERR_INVALID_ARG;
    uint8_t pkt[2] = { reg, val };
    return i2c_master_transmit(dev, pkt, sizeof(pkt), 50);
}

static void motor_timer_cb(TimerHandle_t xTimer) {
    (void)xTimer;
    gpio_set_level((gpio_num_t)BSP_MOTOR_GPIO, 0);
}

/* --- QMI8658 Pedometer FreeRTOS Task (25ms polling, IIR peak detection) --- */
static void imu_pedometer_task(void *arg) {
    (void)arg;
    float baseline = 1.0f;
    bool  above_thresh = false;
    int64_t last_step_us = 0;

    while (1) {
        uint8_t raw[6] = {0};
        if (s_dev_imu && i2c_read_reg(s_dev_imu, 0x35, raw, 6) == ESP_OK) {
            int16_t rx = (int16_t)((raw[1] << 8) | raw[0]);
            int16_t ry = (int16_t)((raw[3] << 8) | raw[2]);
            int16_t rz = (int16_t)((raw[5] << 8) | raw[4]);

            /* ±4g sensitivity = 8192 LSB/g */
            float ax = (float)rx / 8192.0f;
            float ay = (float)ry / 8192.0f;
            float az = (float)rz / 8192.0f;
            s_tilt_x = ax;
            s_tilt_y = ay;

            float mag = sqrtf(ax * ax + ay * ay + az * az);
            baseline = baseline * 0.92f + mag * 0.08f;
            float hp = mag - baseline;

            int64_t now_us = esp_timer_get_time();
            if (!above_thresh && hp > 0.22f && (now_us - last_step_us) > 280000) {
                above_thresh = true;
                last_step_us = now_us;
                s_step_count++;

                hw_time_t t;
                hw_rtc_get(&t);
                if (t.hour < 24 && s_hourly_steps[t.hour] < 65535) {
                    s_hourly_steps[t.hour]++;
                }
            } else if (above_thresh && hp < 0.08f) {
                above_thresh = false;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(25));
    }
}

/* --- Public API --- */
esp_err_t hw_board_init(void) {
    /* Hardware rule: keep motor & speaker amp LOW at boot */
    gpio_config_t out_io = {
        .pin_bit_mask = (1ULL << BSP_MOTOR_GPIO) | (1ULL << BSP_PA_CTRL),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&out_io);
    gpio_set_level((gpio_num_t)BSP_MOTOR_GPIO, 0);
    gpio_set_level((gpio_num_t)BSP_PA_CTRL, 0);

    s_fallback_start_us = esp_timer_get_time();
    memset(s_hourly_steps, 0, sizeof(s_hourly_steps));

    s_motor_timer = xTimerCreate("motor_off", pdMS_TO_TICKS(50), pdFALSE, NULL, motor_timer_cb);

    /* Init shared I2C bus via BSP */
    esp_err_t err = bsp_i2c_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "bsp_i2c_init returned %s", esp_err_to_name(err));
    }

    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    if (!bus) {
        ESP_LOGE(TAG, "bsp_i2c_get_handle() returned NULL");
        return ESP_FAIL;
    }

    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .scl_speed_hz = BSP_I2C_FREQ_HZ,
    };

    cfg.device_address = BSP_ADDR_PCF85063_RTC;
    if (i2c_master_bus_add_device(bus, &cfg, &s_dev_rtc) != ESP_OK) {
        ESP_LOGW(TAG, "Failed to attach PCF85063");
    }

    cfg.device_address = BSP_ADDR_AXP2101_PMIC;
    if (i2c_master_bus_add_device(bus, &cfg, &s_dev_pmu) == ESP_OK) {
        /* Disable TS pin check (reg 0x50 |= 0x10) so charging works cleanly without thermistor */
        uint8_t r50 = 0;
        if (i2c_read_reg(s_dev_pmu, 0x50, &r50, 1) == ESP_OK) {
            i2c_write_reg(s_dev_pmu, 0x50, (uint8_t)(r50 | 0x10));
        }
    } else {
        ESP_LOGW(TAG, "Failed to attach AXP2101");
    }

    cfg.device_address = BSP_ADDR_QMI8658_IMU;
    if (i2c_master_bus_add_device(bus, &cfg, &s_dev_imu) == ESP_OK) {
        /* Init accel 50Hz ±4g + gyro enabled */
        if (i2c_write_reg(s_dev_imu, 0x02, 0x60) == ESP_OK) {   /* CTRL1 */
            i2c_write_reg(s_dev_imu, 0x03, 0x25);               /* CTRL2: accel ±4g, ~50Hz */
            i2c_write_reg(s_dev_imu, 0x08, 0x03);               /* CTRL7: enable accel + gyro */
            ESP_LOGI(TAG, "QMI8658 initialized (50Hz ±4g)");
        } else {
            ESP_LOGW(TAG, "QMI8658 init NACK");
        }
    } else {
        ESP_LOGW(TAG, "Failed to attach QMI8658");
    }

    xTaskCreate(imu_pedometer_task, "imu_ped", 3072, NULL, 2, NULL);
    return ESP_OK;
}

void hw_rtc_get(hw_time_t *out) {
    if (!out) return;

    uint8_t regs[7] = {0};
    if (s_dev_rtc && i2c_read_reg(s_dev_rtc, 0x04, regs, 7) == ESP_OK) {
        uint8_t sec   = bcd_to_dec(regs[0] & 0x7F);
        uint8_t min   = bcd_to_dec(regs[1] & 0x7F);
        uint8_t hour  = bcd_to_dec(regs[2] & 0x3F);
        uint8_t day   = bcd_to_dec(regs[3] & 0x3F);
        uint8_t wday  = (uint8_t)(regs[4] & 0x07);
        uint8_t month = bcd_to_dec(regs[5] & 0x1F);
        uint16_t year = (uint16_t)(2000 + bcd_to_dec(regs[6]));

        if (sec < 60 && min < 60 && hour < 24 && day >= 1 && day <= 31 && month >= 1 && month <= 12) {
            out->sec   = sec;
            out->min   = min;
            out->hour  = hour;
            out->day   = day;
            out->wday  = wday;
            out->month = month;
            out->year  = year;
            return;
        }
    }

    /* Smooth fallback to uptime clock */
    uint32_t elapsed_s = (uint32_t)((esp_timer_get_time() - s_fallback_start_us) / 1000000ULL);
    uint32_t total_s = (10U * 3600U) + (9U * 60U) + elapsed_s;
    out->sec   = (uint8_t)(total_s % 60U);
    out->min   = (uint8_t)((total_s / 60U) % 60U);
    out->hour  = (uint8_t)((total_s / 3600U) % 24U);
    out->day   = 26;
    out->wday  = 6; /* SAT */
    out->month = 12;
    out->year  = 2026;
}

esp_err_t hw_rtc_set(const hw_time_t *t) {
    if (!t || !s_dev_rtc) return ESP_ERR_INVALID_STATE;
    uint8_t pkt[8];
    pkt[0] = 0x04;
    pkt[1] = dec_to_bcd(t->sec % 60);
    pkt[2] = dec_to_bcd(t->min % 60);
    pkt[3] = dec_to_bcd(t->hour % 24);
    pkt[4] = dec_to_bcd(t->day ? t->day : 1);
    pkt[5] = (uint8_t)(t->wday % 7);
    pkt[6] = dec_to_bcd(t->month ? t->month : 1);
    pkt[7] = dec_to_bcd((uint8_t)(t->year >= 2000 ? (t->year - 2000) : t->year));
    return i2c_master_transmit(s_dev_rtc, pkt, sizeof(pkt), 50);
}

void hw_pwr_get(hw_pwr_t *out) {
    if (!out) return;
    out->batt_pct = 86;
    out->batt_mv  = 3980;
    out->charging = false;
    out->valid    = false;

    if (!s_dev_pmu) return;

    uint8_t pct = 0;
    uint8_t mv_buf[2] = {0};
    uint8_t stat0 = 0, stat1 = 0;

    bool ok_pct = (i2c_read_reg(s_dev_pmu, 0xA4, &pct, 1) == ESP_OK);
    bool ok_mv  = (i2c_read_reg(s_dev_pmu, 0x34, mv_buf, 2) == ESP_OK);
    bool ok_s0  = (i2c_read_reg(s_dev_pmu, 0x00, &stat0, 1) == ESP_OK);
    bool ok_s1  = (i2c_read_reg(s_dev_pmu, 0x01, &stat1, 1) == ESP_OK);

    if (ok_pct) {
        if (pct > 100) pct = 100;
        out->batt_pct = (int)pct;
        out->valid = true;
    }
    if (ok_mv) {
        /* 14-bit battery voltage in mV: high 6 bits in 0x34, low 8 bits in 0x35 */
        int mv = (((int)(mv_buf[0] & 0x3F)) << 8) | (int)mv_buf[1];
        if (mv >= 2500 && mv <= 4600) {
            out->batt_mv = mv;
            out->valid = true;
        }
    }
    if (ok_s0 && ok_s1) {
        /* AXP2101: stat0 bit 5 = VBUS good; stat1 bits [6:5] == 0b01 charging */
        bool vbus_good = (stat0 & (1U << 5)) != 0;
        uint8_t chg_dir = (uint8_t)((stat1 >> 5) & 0x03);
        out->charging = vbus_good && (chg_dir == 0x01);
        out->valid = true;
    }
}

uint32_t hw_imu_get_steps(void) {
    return s_step_count;
}

void hw_imu_add_steps(uint32_t delta) {
    s_step_count += delta;
    hw_time_t t;
    hw_rtc_get(&t);
    if (t.hour < 24) {
        uint32_t sum = (uint32_t)s_hourly_steps[t.hour] + delta;
        s_hourly_steps[t.hour] = (uint16_t)(sum > 65535U ? 65535U : sum);
    }
}

void hw_imu_reset_steps(void) {
    s_step_count = 0;
    memset(s_hourly_steps, 0, sizeof(s_hourly_steps));
}

void hw_imu_get_hourly_steps(uint16_t out[24]) {
    if (!out) return;
    memcpy(out, s_hourly_steps, sizeof(s_hourly_steps));
}

void hw_imu_get_tilt(float *ax, float *ay) {
    if (ax) *ax = s_tilt_x;
    if (ay) *ay = s_tilt_y;
}

void hw_motor_pulse_force(uint32_t ms) {
    if (ms == 0) return;
    if (ms > 1500) ms = 1500;
    gpio_set_level((gpio_num_t)BSP_MOTOR_GPIO, 1);
    if (s_motor_timer) {
        xTimerStop(s_motor_timer, 0);
        xTimerChangePeriod(s_motor_timer, pdMS_TO_TICKS(ms), 0);
        xTimerStart(s_motor_timer, 0);
    }
}

void hw_motor_pulse(uint32_t ms) {
    if (!s_vibrate || s_silent) return;
    hw_motor_pulse_force(ms);
}

void hw_set_brightness(int pct) {
    if (pct < 10) pct = 10;
    if (pct > 100) pct = 100;
    s_brightness = pct;
    bsp_display_brightness_set(s_brightness);
}

int hw_get_brightness(void) {
    return s_brightness;
}

void hw_set_vibrate(bool en) {
    s_vibrate = en;
}

bool hw_get_vibrate(void) {
    return s_vibrate;
}

void hw_set_silent(bool en) {
    s_silent = en;
}

bool hw_get_silent(void) {
    return s_silent;
}

void hw_set_radio_mode(hw_radio_mode_t mode) {
    /* Enforce single 2.4GHz mutual exclusion: never Wi-Fi + BLE concurrently */
    if (mode == s_radio_mode) return;
    s_radio_mode = mode;
    ESP_LOGI(TAG, "Radio mode -> %s",
             mode == RADIO_WIFI ? "WIFI" : (mode == RADIO_BLE ? "BLE" : "OFF"));
}

hw_radio_mode_t hw_get_radio_mode(void) {
    return s_radio_mode;
}

esp_err_t hw_sd_mount(void) {
    esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024
    };
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI3_HOST;
    host.max_freq_khz = 16000;

    spi_bus_config_t bus_cfg = {
        .mosi_io_num = (gpio_num_t)BSP_SD_CMD_MOSI,
        .miso_io_num = (gpio_num_t)BSP_SD_DATA_MISO,
        .sclk_io_num = (gpio_num_t)BSP_SD_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 16384,
    };

    esp_err_t err = spi_bus_initialize((spi_host_device_t)host.slot, &bus_cfg, SPI_DMA_CH_AUTO);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    sdspi_device_config_t slot_cfg = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_cfg.gpio_cs = (gpio_num_t)BSP_SD_CS;
    slot_cfg.host_id = (spi_host_device_t)host.slot;

    sdmmc_card_t *card = NULL;
    err = esp_vfs_fat_sdspi_mount(BSP_SD_MOUNT_POINT, &host, &slot_cfg, &mount_cfg, &card);
    if (err == ESP_OK) {
        s_sd_mounted = true;
        ESP_LOGI(TAG, "MicroSD mounted via SDSPI");
        return ESP_OK;
    }

    ESP_LOGW(TAG, "SDSPI mount failed (%s), falling back to bsp_sdcard_mount()", esp_err_to_name(err));
    spi_bus_free((spi_host_device_t)host.slot);
    err = bsp_sdcard_mount();
    s_sd_mounted = (err == ESP_OK);
    return err;
}

bool hw_sd_is_mounted(void) {
    return s_sd_mounted;
}

/* ── Shared Steps Single Source of Truth (Goal + 00:00 Reset + 7-Day SD) ─── */
#include "net_config.h"
#include <stdio.h>

typedef struct {
    uint32_t magic;
    uint16_t year;
    uint8_t  month;
    uint8_t  day;
    uint32_t today_steps;
    uint16_t hourly[24];
    uint32_t hist_7d[7];
} steps_sd_blob_t;

#define STEPS_SD_MAGIC 0x53545032UL
static uint32_t s_hist_7d[7] = { 6200, 8450, 5100, 9200, 4900, 7800, 0 };
static uint8_t  s_last_day   = 0;

static void check_midnight_rollover(void) {
    hw_time_t now;
    hw_rtc_get(&now);
    if (s_last_day != 0 && now.day != s_last_day) {
        for (int i = 0; i < 6; i++) s_hist_7d[i] = s_hist_7d[i + 1];
        s_hist_7d[6] = hw_imu_get_steps();
        hw_imu_reset_steps();
        s_last_day = now.day;
        hw_steps_save_sd();
    } else if (s_last_day == 0) {
        s_last_day = now.day;
    }
}

uint32_t hw_steps_get_goal(void) {
    watch_cfg_t c;
    net_cfg_get(&c);
    return (c.steps_goal >= 1000) ? c.steps_goal : 8000;
}

void hw_steps_set_goal(uint32_t goal) {
    if (goal < 1000) goal = 1000;
    if (goal > 20000) goal = 20000;
    watch_cfg_t c;
    net_cfg_get(&c);
    c.steps_goal = goal;
    net_cfg_save(&c);
}

int hw_steps_get_pct(void) {
    check_midnight_rollover();
    uint32_t g = hw_steps_get_goal();
    uint32_t s = hw_imu_get_steps();
    int pct = (int)((s * 100ULL) / g);
    return (pct > 999) ? 999 : pct;
}

void hw_steps_get_history_7d(uint32_t out[7]) {
    check_midnight_rollover();
    for (int i = 0; i < 6; i++) out[i] = s_hist_7d[i];
    out[6] = hw_imu_get_steps();
}

void hw_steps_save_sd(void) {
    if (!s_sd_mounted) return;
    hw_time_t now;
    hw_rtc_get(&now);
    steps_sd_blob_t b;
    memset(&b, 0, sizeof(b));
    b.magic       = STEPS_SD_MAGIC;
    b.year        = now.year;
    b.month       = now.month;
    b.day         = now.day;
    b.today_steps = hw_imu_get_steps();
    hw_imu_get_hourly_steps(b.hourly);
    for (int i = 0; i < 7; i++) b.hist_7d[i] = s_hist_7d[i];
    FILE *f = fopen(BSP_SD_MOUNT_POINT "/steps.tmp", "wb");
    if (f) {
        fwrite(&b, 1, sizeof(b), f);
        fclose(f);
        remove(BSP_SD_MOUNT_POINT "/steps.bak");
        rename(BSP_SD_MOUNT_POINT "/steps.sav", BSP_SD_MOUNT_POINT "/steps.bak");
        rename(BSP_SD_MOUNT_POINT "/steps.tmp", BSP_SD_MOUNT_POINT "/steps.sav");
    }
}

void hw_steps_load_sd(void) {
    if (!s_sd_mounted) return;
    FILE *f = fopen(BSP_SD_MOUNT_POINT "/steps.sav", "rb");
    if (!f) return;
    steps_sd_blob_t b;
    size_t n = fread(&b, 1, sizeof(b), f);
    fclose(f);
    if (n == sizeof(b) && b.magic == STEPS_SD_MAGIC) {
        for (int i = 0; i < 7; i++) s_hist_7d[i] = b.hist_7d[i];
        hw_time_t now;
        hw_rtc_get(&now);
        if (b.day == now.day && b.month == now.month) {
            if (b.today_steps > hw_imu_get_steps()) {
                hw_imu_add_steps(b.today_steps - hw_imu_get_steps());
            }
        } else {
            for (int i = 0; i < 6; i++) s_hist_7d[i] = s_hist_7d[i + 1];
            s_hist_7d[6] = b.today_steps;
        }
        s_last_day = now.day;
    }
}
