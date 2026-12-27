#include "ui_router.h"
#include "bsp/esp-bsp.h"
#include "hw_board.h"
#include "watch_theme.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MAX_IMAGES   64
#define MAX_NAME_LEN 48

static char s_files[MAX_IMAGES][MAX_NAME_LEN];
static int  s_file_count = 0;
static int  s_cur_idx    = 0;
static bool s_hud_vis    = true;

static lv_obj_t *s_img       = NULL;
static lv_obj_t *s_hud_top   = NULL;
static lv_obj_t *s_hud_bot   = NULL;
static lv_obj_t *s_lbl_info  = NULL;
static lv_obj_t *s_lbl_empty = NULL;

static int cmp_str(const void *a, const void *b) {
    return strcasecmp((const char *)a, (const char *)b);
}

static bool has_png_ext(const char *name) {
    size_t len = strlen(name);
    return (len > 4 && strcasecmp(name + len - 4, ".png") == 0);
}

static void scan_images_dir(void) {
    s_file_count = 0;
    char dir_path[64];
    snprintf(dir_path, sizeof(dir_path), "%s/IMAGES", BSP_SD_MOUNT_POINT);
    DIR *dir = opendir(dir_path);
    if (!dir) return;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL && s_file_count < MAX_IMAGES) {
        if (ent->d_name[0] == '.') continue;
        if (!has_png_ext(ent->d_name)) continue;
        strncpy(s_files[s_file_count], ent->d_name, MAX_NAME_LEN - 1);
        s_files[s_file_count][MAX_NAME_LEN - 1] = '\0';
        s_file_count++;
    }
    closedir(dir);
    if (s_file_count > 1) {
        qsort(s_files, (size_t)s_file_count, MAX_NAME_LEN, cmp_str);
    }
}

static void show_current_image(void) {
    if (!s_img || !s_lbl_info || !s_lbl_empty) return;
    if (s_file_count <= 0) {
        lv_label_set_text(s_lbl_info, "No PNG in /IMAGES");
        lv_obj_remove_flag(s_lbl_empty, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_add_flag(s_lbl_empty, LV_OBJ_FLAG_HIDDEN);
    char lv_path[80];
    snprintf(lv_path, sizeof(lv_path), "A:/IMAGES/%s", s_files[s_cur_idx]);
    lv_image_set_src(s_img, lv_path);

    char title[80];
    snprintf(title, sizeof(title), "%d/%d  %s", s_cur_idx + 1, s_file_count, s_files[s_cur_idx]);
    lv_label_set_text(s_lbl_info, title);
}

static void set_hud(bool vis) {
    s_hud_vis = vis;
    if (s_hud_top) {
        if (vis) lv_obj_remove_flag(s_hud_top, LV_OBJ_FLAG_HIDDEN);
        else     lv_obj_add_flag(s_hud_top, LV_OBJ_FLAG_HIDDEN);
    }
    if (s_hud_bot) {
        if (vis) lv_obj_remove_flag(s_hud_bot, LV_OBJ_FLAG_HIDDEN);
        else     lv_obj_add_flag(s_hud_bot, LV_OBJ_FLAG_HIDDEN);
    }
}

static void nav_delta(int delta) {
    if (s_file_count <= 0) return;
    s_cur_idx = (s_cur_idx + delta + s_file_count) % s_file_count;
    show_current_image();
}

static void on_img_click(lv_event_t *e) {
    (void)e;
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t pt;
    lv_indev_get_point(indev, &pt);
    if (pt.x < 105)      nav_delta(-1);
    else if (pt.x > 305) nav_delta(1);
    else                 set_hud(!s_hud_vis);
}

static void on_prev(lv_event_t *e) { (void)e; nav_delta(-1); }
static void on_next(lv_event_t *e) { (void)e; nav_delta(1); }
static void on_back(lv_event_t *e) { (void)e; ui_navigate(SCR_SETTINGS); }

void scr_gallery_create(lv_obj_t *scr) {
    scan_images_dir();

    s_img = lv_image_create(scr);
    lv_obj_set_size(s_img, WATCH_DISP_W, WATCH_DISP_H);
    lv_obj_center(s_img);
    lv_obj_add_flag(s_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_img, on_img_click, LV_EVENT_CLICKED, NULL);

    s_lbl_empty = lv_label_create(scr);
    lv_label_set_text(s_lbl_empty, hw_sd_is_mounted() ? "No PNG files found\nin /sdcard/IMAGES/" : "MicroSD not mounted");
    lv_obj_set_style_text_color(s_lbl_empty, lv_color_hex(COL_AMBER), 0);
    lv_obj_set_style_text_font(s_lbl_empty, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_align(s_lbl_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(s_lbl_empty);

    /* Top HUD inside safe zone */
    s_hud_top = lv_obj_create(scr);
    lv_obj_set_size(s_hud_top, WATCH_DISP_W - (WATCH_SAFE_CORNER_X * 2), 42);
    lv_obj_align(s_hud_top, LV_ALIGN_TOP_MID, 0, WATCH_SAFE_TOP);
    lv_obj_set_style_bg_color(s_hud_top, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(s_hud_top, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_hud_top, 0, 0);
    lv_obj_set_style_radius(s_hud_top, 16, 0);
    lv_obj_remove_flag(s_hud_top, LV_OBJ_FLAG_SCROLLABLE);

    s_lbl_info = lv_label_create(s_hud_top);
    lv_obj_set_style_text_color(s_lbl_info, lv_color_hex(COL_CYAN), 0);
    lv_obj_set_style_text_font(s_lbl_info, &lv_font_montserrat_14, 0);
    lv_obj_center(s_lbl_info);

    /* Bottom HUD inside safe zone */
    s_hud_bot = lv_obj_create(scr);
    lv_obj_set_size(s_hud_bot, WATCH_DISP_W - (WATCH_SAFE_BTN_X * 2), 56);
    lv_obj_align(s_hud_bot, LV_ALIGN_BOTTOM_MID, 0, -WATCH_SAFE_BOTTOM);
    lv_obj_set_style_bg_color(s_hud_bot, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(s_hud_bot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_hud_bot, 0, 0);
    lv_obj_set_style_radius(s_hud_bot, 28, 0);
    lv_obj_set_style_pad_hor(s_hud_bot, 8, 0);
    lv_obj_set_flex_flow(s_hud_bot, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_hud_bot, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(s_hud_bot, LV_OBJ_FLAG_SCROLLABLE);

    watch_create_pill_btn(s_hud_bot, LV_SYMBOL_LEFT, COL_CARD2, 86, 44, on_prev);
    watch_create_pill_btn(s_hud_bot, "Back", COL_BLUE, 102, 44, on_back);
    watch_create_pill_btn(s_hud_bot, LV_SYMBOL_RIGHT, COL_CARD2, 86, 44, on_next);

    show_current_image();
}

void scr_gallery_destroy(void) {
    s_img = NULL;
    s_hud_top = NULL;
    s_hud_bot = NULL;
    s_lbl_info = NULL;
    s_lbl_empty = NULL;
}
