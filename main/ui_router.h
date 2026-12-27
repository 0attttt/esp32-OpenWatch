#ifndef UI_ROUTER_H
#define UI_ROUTER_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SCR_WATCHFACE = 0,
    SCR_CONTROL_CENTER,
    SCR_LAUNCHER,
    SCR_WIDGETS,
    SCR_CLOCK,
    SCR_STEPS,
    SCR_CALENDAR,
    SCR_WEATHER,
    SCR_MUSIC_REMOTE,
    SCR_CALCULATOR,
    SCR_FLASHLIGHT,
    SCR_NOTIFICATIONS,
    SCR_SETTINGS,
    SCR_POWER,
    SCR_GALLERY,
    SCR_GAMES,
    SCR_COUNT
} screen_id_t;

void        ui_router_init(void);
void        ui_navigate(screen_id_t id);
void        ui_go_back(void);
screen_id_t ui_get_current_screen(void);

/* Watchface */
void scr_watchface_create(lv_obj_t *scr);
void scr_watchface_destroy(void);
void scr_watchface_open_picker(void);
void scr_watchface_lp_feedback(int pct);
bool scr_watchface_picker_open(void);
void scr_watchface_picker_step(int delta);

/* Control Center */
void scr_control_center_create(lv_obj_t *scr);
void scr_control_center_destroy(void);

/* Honeycomb Launcher */
void scr_launcher_create(lv_obj_t *scr);
void scr_launcher_destroy(void);

/* Quick Widgets */
void scr_widgets_create(lv_obj_t *scr);
void scr_widgets_destroy(void);

/* Clock Suite */
void scr_clock_create(lv_obj_t *scr);
void scr_clock_on_pause(void);
void scr_clock_destroy(void);

/* Steps */
void scr_steps_create(lv_obj_t *scr);
void scr_steps_on_pause(void);
void scr_steps_destroy(void);

/* Calendar */
void scr_calendar_create(lv_obj_t *scr);
void scr_calendar_destroy(void);

/* Weather */
void scr_weather_stocks_create(lv_obj_t *scr);
void scr_weather_stocks_destroy(void);

/* Music & Remote */
void scr_music_remote_create(lv_obj_t *scr);
void scr_music_remote_destroy(void);

/* Calculator */
void scr_calculator_create(lv_obj_t *scr);
void scr_calculator_destroy(void);

/* Flashlight */
void scr_flashlight_create(lv_obj_t *scr);
void scr_flashlight_on_pause(void);
void scr_flashlight_destroy(void);

/* Notifications */
void scr_notifications_create(lv_obj_t *scr);
void scr_notifications_destroy(void);
void notif_push(const char *app, const char *title, const char *body);

/* Settings */
void scr_settings_create(lv_obj_t *scr);
void scr_settings_on_pause(void);
void scr_settings_destroy(void);

/* Power */
void scr_power_create(lv_obj_t *scr);
void scr_power_destroy(void);

/* Gallery */
void scr_gallery_create(lv_obj_t *scr);
void scr_gallery_destroy(void);

/* Offline Mini-Games (Puzzle Box / Dino / XO / Pong) */
void scr_games_create(lv_obj_t *scr);
void scr_games_on_pause(void);
void scr_games_destroy(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_ROUTER_H */
