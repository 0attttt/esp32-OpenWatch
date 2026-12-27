#include "ui_router.h"
#include "bsp/esp-bsp.h"
#include "hw_board.h"
#include "watch_theme.h"

#include <stdlib.h>

typedef struct {
    void (*create)(lv_obj_t *scr);
    void (*on_pause)(void);
    void (*destroy)(void);
} screen_entry_t;

static screen_id_t s_cur_id     = SCR_WATCHFACE;
static screen_id_t s_prev_id    = SCR_WATCHFACE;
static bool        s_has_active = false;
static lv_timer_t *s_edge_timer = NULL;

/* Global edge-zone gesture tracker */
static bool     s_touch_down = false;
static int      s_start_x    = 0;
static int      s_start_y    = 0;
static int      s_last_x     = 0;
static int      s_last_y     = 0;
static uint32_t s_press_ms   = 0;
static bool     s_lp_fired   = false;

static const screen_entry_t s_table[SCR_COUNT] = {
    [SCR_WATCHFACE]      = { scr_watchface_create,      NULL,                    scr_watchface_destroy },
    [SCR_CONTROL_CENTER] = { scr_control_center_create, NULL,                    scr_control_center_destroy },
    [SCR_LAUNCHER]       = { scr_launcher_create,       NULL,                    scr_launcher_destroy },
    [SCR_WIDGETS]        = { scr_widgets_create,        NULL,                    scr_widgets_destroy },
    [SCR_CLOCK]          = { scr_clock_create,          scr_clock_on_pause,      scr_clock_destroy },
    [SCR_STEPS]          = { scr_steps_create,          scr_steps_on_pause,      scr_steps_destroy },
    [SCR_CALENDAR]       = { scr_calendar_create,       NULL,                    scr_calendar_destroy },
    [SCR_WEATHER]        = { scr_weather_stocks_create, NULL,                    scr_weather_stocks_destroy },
    [SCR_MUSIC_REMOTE]   = { scr_music_remote_create,   NULL,                    scr_music_remote_destroy },
    [SCR_CALCULATOR]     = { scr_calculator_create,     NULL,                    scr_calculator_destroy },
    [SCR_FLASHLIGHT]     = { scr_flashlight_create,     scr_flashlight_on_pause, scr_flashlight_destroy },
    [SCR_NOTIFICATIONS]  = { scr_notifications_create,  NULL,                    scr_notifications_destroy },
    [SCR_SETTINGS]       = { scr_settings_create,       scr_settings_on_pause,   scr_settings_destroy },
    [SCR_POWER]          = { scr_power_create,          NULL,                    scr_power_destroy },
    [SCR_GALLERY]        = { scr_gallery_create,        NULL,                    scr_gallery_destroy },
    [SCR_GAMES]          = { scr_games_create,          scr_games_on_pause,      scr_games_destroy },
};

static void edge_gesture_poll_cb(lv_timer_t *t) {
    (void)t;
    lv_indev_t *indev = bsp_display_get_input_dev();
    if (!indev) return;

    lv_indev_state_t st = lv_indev_get_state(indev);
    lv_point_t pt;
    lv_indev_get_point(indev, &pt);
    uint32_t now_ms = lv_tick_get();

    if (st == LV_INDEV_STATE_PRESSED) {
        if (!s_touch_down) {
            s_touch_down = true;
            s_start_x = pt.x;
            s_start_y = pt.y;
            s_last_x  = pt.x;
            s_last_y  = pt.y;
            s_press_ms = now_ms;
            s_lp_fired = false;
        } else {
            s_last_x = pt.x;
            s_last_y = pt.y;

            /* 2000ms Long-Press on Watchface opens Watchface Picker */
            if (s_cur_id == SCR_WATCHFACE && !scr_watchface_picker_open() && !s_lp_fired) {
                int moved = abs(s_last_x - s_start_x) + abs(s_last_y - s_start_y);
                uint32_t held = now_ms - s_press_ms;
                if (moved > 26) {
                    s_lp_fired = true; /* cancel long-press if dragging */
                    scr_watchface_lp_feedback(0);
                } else if (held >= 2000) {
                    s_lp_fired = true;
                    scr_watchface_lp_feedback(0);
                    hw_motor_pulse(35);
                    scr_watchface_open_picker();
                } else if (held >= 300) {
                    int pct = (int)(((held - 300U) * 100U) / 1700U);
                    scr_watchface_lp_feedback(pct > 100 ? 100 : pct);
                }
            }
        }
    } else if (s_touch_down) {
        /* Touch released */
        s_touch_down = false;
        if (s_cur_id == SCR_WATCHFACE) {
            scr_watchface_lp_feedback(0);
        }
        if (s_lp_fired) {
            s_lp_fired = false;
            return;
        }

        int dx = s_last_x - s_start_x;
        int dy = s_last_y - s_start_y;

        if (s_cur_id == SCR_WATCHFACE) {
            if (scr_watchface_picker_open()) {
                if (dx < -55 && abs(dy) < 90) {
                    scr_watchface_picker_step(1);
                } else if (dx > 55 && abs(dy) < 90) {
                    scr_watchface_picker_step(-1);
                }
                return;
            }
            if (s_start_y < 80 && dy > 55) {
                ui_navigate(SCR_CONTROL_CENTER);
            } else if (dx < -60 && abs(dy) < 90) {
                ui_navigate(SCR_LAUNCHER);
            } else if (dx > 60 && abs(dy) < 90) {
                ui_navigate(SCR_NOTIFICATIONS);
            }
        } else if (s_cur_id == SCR_NOTIFICATIONS) {
            if (s_start_y > 415 && dy < -55) {
                ui_navigate(SCR_WATCHFACE);
            } else if (s_start_x > 360 && dx < -60) {
                ui_navigate(SCR_WATCHFACE);
            }
        } else if (s_cur_id == SCR_LAUNCHER) {
            if (s_start_y > 415 && dy < -55) {
                ui_navigate(SCR_WATCHFACE);
            } else if (s_start_x > 360 && dx < -60) {
                ui_navigate(SCR_WIDGETS);
            } else if (s_start_x < 50 && dx > 60) {
                ui_navigate(SCR_WATCHFACE);
            }
        } else if (s_cur_id == SCR_WIDGETS) {
            if (s_start_y > 415 && dy < -55) {
                ui_navigate(SCR_WATCHFACE);
            } else if (s_start_x < 50 && dx > 60) {
                ui_navigate(SCR_LAUNCHER);
            }
        } else {
            /* Any other app: Bottom edge swipe up -> Home; Left edge swipe right -> Back */
            if (s_start_y > 415 && dy < -55) {
                ui_navigate(SCR_WATCHFACE);
            } else if (s_start_x < 50 && dx > 60) {
                ui_go_back();
            }
        }
    }
}

void ui_router_init(void) {
    s_cur_id = SCR_WATCHFACE;
    s_prev_id = SCR_WATCHFACE;
    s_has_active = false;
    if (!s_edge_timer) {
        s_edge_timer = lv_timer_create(edge_gesture_poll_cb, 35, NULL);
    }
}

screen_id_t ui_get_current_screen(void) {
    return s_cur_id;
}

void ui_go_back(void) {
    if (s_cur_id == SCR_GALLERY) {
        ui_navigate(SCR_SETTINGS);
    } else if (s_cur_id == SCR_CONTROL_CENTER || s_cur_id == SCR_NOTIFICATIONS || s_cur_id == SCR_LAUNCHER) {
        ui_navigate(SCR_WATCHFACE);
    } else if (s_cur_id == SCR_WIDGETS) {
        ui_navigate(SCR_LAUNCHER);
    } else if (s_prev_id != s_cur_id && s_prev_id < SCR_COUNT) {
        ui_navigate(s_prev_id);
    } else {
        ui_navigate(SCR_LAUNCHER);
    }
}

void ui_navigate(screen_id_t id) {
    if (id >= SCR_COUNT) return;

    if (s_has_active) {
        if (s_table[s_cur_id].on_pause != NULL) {
            s_table[s_cur_id].on_pause();
        }
        if (s_table[s_cur_id].destroy != NULL) {
            s_table[s_cur_id].destroy();
        }
        if (id != s_cur_id) {
            s_prev_id = s_cur_id;
        }
    }

    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);
    watch_style_screen(scr);

    s_cur_id = id;
    s_has_active = true;
    s_lp_fired = false;

    if (s_table[id].create != NULL) {
        s_table[id].create(scr);
    }
}
