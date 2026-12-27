#include "hw_power_sleep.h"

#include "esp_err.h"
#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "esp32_board_pins.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hw_board.h"
#include "lvgl.h"
#include "net_config.h"
#include "ui_router.h"

static const char *TAG = "pwr_sleep";
static volatile bool s_sleeping = false;
static bool s_started = false;

bool hw_is_display_sleeping(void) {
    return s_sleeping;
}

void hw_sleep_display(void) {
    if (s_sleeping) return;
    s_sleeping = true;
    /* Hardware safety rule: keep motor & speaker amp LOW in standby */
    gpio_set_level((gpio_num_t)BSP_MOTOR_GPIO, 0);
    gpio_set_level((gpio_num_t)BSP_PA_CTRL, 0);
    bsp_display_brightness_set(0);
    ESP_LOGI(TAG, "Display standby ON");
}

void hw_wake_display(void) {
    if (!s_sleeping) return;
    s_sleeping = false;
    bsp_display_brightness_set(hw_get_brightness());
    if (bsp_display_lock(50)) {
        lv_display_trigger_activity(NULL);
        bsp_display_unlock();
    }
    ESP_LOGI(TAG, "Display wake");
}

static void power_sleep_task(void *arg) {
    (void)arg;

    /* PWR button (GPIO10) is Active-HIGH via inverter + 10k pull-up */
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << BSP_BTN_PWR),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io);

    bool prev_pwr = false;
    int  pwr_held_ms = 0;
    bool long_fired = false;

    while (1) {
        /* 1. Check PWR button (Active-HIGH) */
        bool pwr_now = (gpio_get_level((gpio_num_t)BSP_BTN_PWR) == 1);
        if (pwr_now) {
            pwr_held_ms += 100;
            if (!long_fired && pwr_held_ms >= 1500) {
                long_fired = true;
                hw_wake_display();
                if (bsp_display_lock(100)) {
                    ui_navigate(SCR_POWER);
                    bsp_display_unlock();
                }
            }
        } else {
            if (prev_pwr && !long_fired && pwr_held_ms >= 40) {
                /* Short press:
                 *  - If sleeping -> Wake
                 *  - Else if on any app (not Watchface) -> Home (with auto-save)
                 *  - Else on Watchface -> Standby Sleep
                 */
                if (s_sleeping) {
                    hw_wake_display();
                } else if (bsp_display_lock(50)) {
                    screen_id_t cur = ui_get_current_screen();
                    if (cur != SCR_WATCHFACE) {
                        ui_navigate(SCR_WATCHFACE);
                        bsp_display_unlock();
                    } else {
                        bsp_display_unlock();
                        hw_sleep_display();
                    }
                }
            }
            pwr_held_ms = 0;
            long_fired = false;
        }
        prev_pwr = pwr_now;

        /* 2. Check inactivity timeout & wrist-raise wake */
        uint32_t inactive_ms = 0;
        if (bsp_display_lock(20)) {
            inactive_ms = lv_display_get_inactive_time(NULL);
            bsp_display_unlock();
        }

        watch_cfg_t cfg;
        net_cfg_get(&cfg);

        if (s_sleeping) {
            /* Touch wake */
            if (inactive_ms < 400) {
                hw_wake_display();
            } else if (cfg.wrist_wake) {
                /* QMI8658 wrist-raise tilt wake (enabled in Settings) */
                float ax = 0.0f, ay = 0.0f;
                hw_imu_get_tilt(&ax, &ay);
                if (ay > 0.45f && ay < 0.98f && ax > -0.55f && ax < 0.55f) {
                    hw_wake_display();
                }
            }
        } else if (!net_webconfig_is_running()) {
            if (cfg.sleep_timeout_s > 0 &&
                inactive_ms >= ((uint32_t)cfg.sleep_timeout_s * 1000U)) {
                hw_sleep_display();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void hw_power_sleep_start(void) {
    if (s_started) return;
    s_started = true;
    xTaskCreate(power_sleep_task, "pwr_sleep", 3584, NULL, 2, NULL);
}
