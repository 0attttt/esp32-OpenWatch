#include "ui_router.h"
#include "hw_board.h"
#include "omni_return.h"
#include "watch_theme.h"

#include "driver/gpio.h"
#include "esp32_board_pins.h"
#include "esp_sleep.h"
#include "esp_system.h"

#include <stdio.h>

static lv_obj_t *s_lbl_batt = NULL;

static void on_back(lv_event_t *e) {
    (void)e;
    ui_navigate(SCR_LAUNCHER);
}

static void on_deep_sleep(lv_event_t *e) {
    (void)e;
    /* Hardware safety rule: keep motor & speaker amp LOW in deep sleep */
    gpio_set_level((gpio_num_t)BSP_MOTOR_GPIO, 0);
    gpio_set_level((gpio_num_t)BSP_PA_CTRL, 0);
    gpio_hold_en((gpio_num_t)BSP_MOTOR_GPIO);
    gpio_hold_en((gpio_num_t)BSP_PA_CTRL);
    esp_deep_sleep_start();
}

static void on_restart(lv_event_t *e) {
    (void)e;
    esp_restart();
}

static void on_omni(lv_event_t *e) {
    (void)e;
    omni_return_to_launcher();
}

static void on_power_off(lv_event_t *e) {
    (void)e;
    gpio_set_level((gpio_num_t)BSP_MOTOR_GPIO, 0);
    gpio_set_level((gpio_num_t)BSP_PA_CTRL, 0);
    gpio_hold_en((gpio_num_t)BSP_MOTOR_GPIO);
    gpio_hold_en((gpio_num_t)BSP_PA_CTRL);
    esp_deep_sleep_start();
}

void scr_power_create(lv_obj_t *scr) {
    hw_pwr_t pwr;
    hw_pwr_get(&pwr);
    char bbuf[16];
    snprintf(bbuf, sizeof(bbuf), "%d%%", pwr.batt_pct);

    watch_create_header(scr, LV_SYMBOL_CLOSE " Back", on_back, "Power", bbuf, &s_lbl_batt);

    lv_obj_t *col = lv_obj_create(scr);
    lv_obj_set_size(col, WATCH_DISP_W - (WATCH_SAFE_BTN_X * 2), 340);
    lv_obj_align(col, LV_ALIGN_CENTER, 0, 12);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_set_style_pad_all(col, 0, 0);
    lv_obj_set_style_pad_row(col, 16, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(col, LV_OBJ_FLAG_SCROLLABLE);

    int bw = WATCH_DISP_W - (WATCH_SAFE_BTN_X * 2);
    watch_create_pill_btn(col, "Deep Sleep",     COL_BLUE,   bw, 60, on_deep_sleep);
    watch_create_pill_btn(col, "Restart Watch",  COL_AMBER,  bw, 60, on_restart);
    watch_create_pill_btn(col, "Return to Omni", COL_PURPLE, bw, 60, on_omni);
    watch_create_pill_btn(col, "Power Off",      COL_RED,    bw, 60, on_power_off);

    char vbuf[32];
    snprintf(vbuf, sizeof(vbuf), "%.2f V%s",
             (double)pwr.batt_mv / 1000.0, pwr.charging ? "  Charging" : "");
    lv_obj_t *lbl_v = lv_label_create(scr);
    lv_label_set_text(lbl_v, vbuf);
    lv_obj_set_style_text_color(lbl_v, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(lbl_v, &lv_font_montserrat_16, 0);
    lv_obj_align(lbl_v, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);
}

void scr_power_destroy(void) {
    s_lbl_batt = NULL;
}
