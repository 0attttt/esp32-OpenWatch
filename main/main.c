/*
 * MYWATCH.BIN — Core Watch OS v2
 * Waveshare ESP32-S3-Touch-AMOLED-2.06 (410x502)
 *
 * Physical Buttons:
 *   - BOOT (GPIO0, Active-LOW):
 *       Short press -> Toggle Launcher <-> Watchface
 *       Hold >=1.2s -> Return directly to Omni OS launcher
 *   - PWR (GPIO10, Active-HIGH, handled in hw_power_sleep.c):
 *       Short press -> Wake / Home (auto-save) / Standby Sleep
 *       Hold >=1.5s -> Power Menu
 */

#include "esp_err.h"
#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "esp32_board_pins.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hw_board.h"
#include "hw_power_sleep.h"
#include "net_config.h"
#include "omni_return.h"
#include "ui_router.h"

static const char *TAG = "mywatch";

static void boot_button_task(void *arg) {
    (void)arg;
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << BSP_BTN_BOOT),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io);

    bool prev_down = false;
    int  held_ms = 0;
    while (1) {
        bool down = (gpio_get_level((gpio_num_t)BSP_BTN_BOOT) == 0);
        if (down) {
            held_ms += 50;
            if (held_ms >= 1200) {
                ESP_LOGI(TAG, "BOOT long-press -> returning to Omni OS");
                omni_return_to_launcher();
            }
        } else {
            if (prev_down && held_ms >= 40 && held_ms < 1200) {
                if (hw_is_display_sleeping()) {
                    hw_wake_display();
                } else if (bsp_display_lock(50)) {
                    screen_id_t cur = ui_get_current_screen();
                    ui_navigate(cur == SCR_LAUNCHER ? SCR_WATCHFACE : SCR_LAUNCHER);
                    bsp_display_unlock();
                }
            }
            held_ms = 0;
        }
        prev_down = down;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void app_main(void) {
    ESP_LOGI(TAG, "Booting Core Watch OS v2...");

    hw_board_init();
    net_cfg_load(NULL);

    esp_err_t sd_err = hw_sd_mount();
    if (sd_err != ESP_OK) {
        ESP_LOGW(TAG, "MicroSD not mounted: %s", esp_err_to_name(sd_err));
    } else {
        hw_steps_load_sd();
    }

    bsp_display_start();
    hw_set_brightness(85);

    bsp_display_lock(0);
    ui_router_init();
    ui_navigate(SCR_WATCHFACE);
    bsp_display_unlock();

    xTaskCreate(boot_button_task, "boot_btn", 3072, NULL, 3, NULL);
    hw_power_sleep_start();
    ESP_LOGI(TAG, "Core Watch OS v2 ready");
}
