#include "ui_router.h"
#include "esp_err.h"
#include "bsp/esp-bsp.h"
#include "hw_board.h"
#include "watch_theme.h"

static int s_saved_bright = 85;

static void restore_brightness(void) {
    hw_set_brightness(s_saved_bright);
}

static void on_tap_exit(lv_event_t *e) {
    (void)e;
    restore_brightness();
    ui_go_back();
}

void scr_flashlight_create(lv_obj_t *scr) {
    s_saved_bright = hw_get_brightness();

    lv_obj_t *torch = lv_obj_create(scr);
    lv_obj_set_size(torch, WATCH_DISP_W, WATCH_DISP_H);
    lv_obj_center(torch);
    lv_obj_set_style_bg_color(torch, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(torch, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(torch, 0, 0);
    lv_obj_set_style_pad_all(torch, 0, 0);
    lv_obj_remove_flag(torch, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(torch, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(torch, on_tap_exit, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl = lv_label_create(torch);
    lv_label_set_text(lbl, "Tap to close");
    lv_obj_set_style_text_color(lbl, lv_color_hex(0x888E99), 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
    lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);

    /* Boost AMOLED panel to 100% brightness */
    bsp_display_brightness_set(100);
}

void scr_flashlight_on_pause(void) {
    restore_brightness();
}

void scr_flashlight_destroy(void) {
    restore_brightness();
}
