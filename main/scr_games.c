#include "ui_router.h"
#include "hw_board.h"
#include "watch_theme.h"

#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* --------------------------------------------------------------------------
 * Constants & Paths
 * -------------------------------------------------------------------------- */
#define GAMES_DIR        "/sdcard/games"
#define SAV_PUZZLE_PATH  "/sdcard/games/puzzle.sav"
#define SAV_DINO_PATH    "/sdcard/games/dino.sav"
#define SAV_XO_PATH      "/sdcard/games/xo.sav"
#define SAV_PONG_PATH    "/sdcard/games/pong.sav"

#define PZ_GRID          5
#define PZ_PAIRS         4
#define PZ_NUM_LEVELS    6
#define PZ_MAX_PATH      25
#define PZ_CELL_SZ       52
#define PZ_GAP           6
#define PZ_PAD           10
#define PZ_STEP          (PZ_CELL_SZ + PZ_GAP)
#define PZ_BOARD_SZ      (PZ_PAD * 2 + PZ_GRID * PZ_CELL_SZ + (PZ_GRID - 1) * PZ_GAP)

#define DINO_ARENA_W     358
#define DINO_ARENA_H     356
#define DINO_GROUND_Y    292
#define DINO_W           34
#define DINO_H           42
#define DINO_X           48
#define DINO_OBS_COUNT   2

#define PONG_ARENA_W     358
#define PONG_ARENA_H     312
#define PONG_PAD_W       84
#define PONG_CPU_W       80
#define PONG_PAD_H       12
#define PONG_BALL_SZ     16
#define PONG_TOP_Y       18
#define PONG_BOT_Y       (PONG_ARENA_H - 18 - PONG_PAD_H)

typedef enum {
    VIEW_HUB = 0,
    VIEW_PUZZLE,
    VIEW_DINO,
    VIEW_XO,
    VIEW_PONG
} game_view_t;

/* --------------------------------------------------------------------------
 * Persistent Save Structs
 * -------------------------------------------------------------------------- */
typedef struct {
    uint32_t magic;
    uint8_t  level;
    uint16_t cleared;
} puzzle_save_t;

typedef struct {
    uint32_t magic;
    uint32_t high_score;
} dino_save_t;

typedef struct {
    uint32_t magic;
    uint8_t  board[9];   /* 0=empty, 1=X, 2=O */
    uint8_t  turn;       /* 1=X, 2=O */
    uint8_t  state;      /* 0=playing, 1=X win, 2=O win, 3=draw */
    uint16_t wins;
    uint16_t draws;
    uint16_t losses;
} xo_save_t;

typedef struct {
    uint32_t magic;
    uint32_t high_score;
    uint8_t  tilt_mode;
} pong_save_t;

#define MAGIC_PUZZLE  0x505A3031U
#define MAGIC_DINO    0x444E3031U
#define MAGIC_XO      0x584F3031U
#define MAGIC_PONG    0x504E3031U

/* --------------------------------------------------------------------------
 * Module State
 * -------------------------------------------------------------------------- */
static lv_obj_t   *s_root = NULL;
static game_view_t s_view = VIEW_HUB;
static bool        s_loaded_once = false;

static puzzle_save_t s_pz_sav   = { MAGIC_PUZZLE, 0, 0 };
static dino_save_t   s_dino_sav = { MAGIC_DINO, 0 };
static xo_save_t     s_xo_sav   = { MAGIC_XO, {0}, 1, 0, 0, 0, 0 };
static pong_save_t   s_pong_sav = { MAGIC_PONG, 0, 0 };

/* --------------------------------------------------------------------------
 * Atomic SD Save Helpers
 * -------------------------------------------------------------------------- */
static void games_ensure_dir(void) {
    if (!hw_sd_is_mounted()) return;
    if (mkdir(GAMES_DIR, 0777) != 0 && errno != EEXIST) {
        /* ignore if already exists or cannot create */
    }
}

static bool atomic_write_file(const char *path, const void *data, size_t len) {
    if (!hw_sd_is_mounted() || !path || !data || len == 0) return false;
    games_ensure_dir();

    char tmp_path[96];
    char bak_path[96];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
    snprintf(bak_path, sizeof(bak_path), "%s.bak", path);

    FILE *f = fopen(tmp_path, "wb");
    if (!f) return false;
    size_t w = fwrite(data, 1, len, f);
    fflush(f);
    fclose(f);
    if (w != len) {
        remove(tmp_path);
        return false;
    }

    remove(bak_path);
    rename(path, bak_path);
    if (rename(tmp_path, path) != 0) {
        remove(tmp_path);
        return false;
    }
    return true;
}

static bool atomic_read_file(const char *path, void *out, size_t len) {
    if (!hw_sd_is_mounted() || !path || !out || len == 0) return false;

    FILE *f = fopen(path, "rb");
    if (f) {
        size_t r = fread(out, 1, len, f);
        fclose(f);
        if (r == len) return true;
    }

    char bak_path[96];
    snprintf(bak_path, sizeof(bak_path), "%s.bak", path);
    f = fopen(bak_path, "rb");
    if (f) {
        size_t r = fread(out, 1, len, f);
        fclose(f);
        if (r == len) return true;
    }
    return false;
}

static void load_all_saves(void) {
    if (s_loaded_once) return;
    s_loaded_once = true;

    puzzle_save_t pz;
    if (atomic_read_file(SAV_PUZZLE_PATH, &pz, sizeof(pz)) && pz.magic == MAGIC_PUZZLE) {
        if (pz.level >= PZ_NUM_LEVELS) pz.level = 0;
        s_pz_sav = pz;
    }

    dino_save_t dn;
    if (atomic_read_file(SAV_DINO_PATH, &dn, sizeof(dn)) && dn.magic == MAGIC_DINO) {
        s_dino_sav = dn;
    }

    xo_save_t xo;
    if (atomic_read_file(SAV_XO_PATH, &xo, sizeof(xo)) && xo.magic == MAGIC_XO) {
        if (xo.turn != 1 && xo.turn != 2) xo.turn = 1;
        if (xo.state > 3) xo.state = 0;
        for (int i = 0; i < 9; i++) {
            if (xo.board[i] > 2) xo.board[i] = 0;
        }
        s_xo_sav = xo;
    }

    pong_save_t pg;
    if (atomic_read_file(SAV_PONG_PATH, &pg, sizeof(pg)) && pg.magic == MAGIC_PONG) {
        pg.tilt_mode = pg.tilt_mode ? 1 : 0;
        s_pong_sav = pg;
    }
}

static void save_puzzle(void) {
    s_pz_sav.magic = MAGIC_PUZZLE;
    atomic_write_file(SAV_PUZZLE_PATH, &s_pz_sav, sizeof(s_pz_sav));
}

static void save_dino(void) {
    s_dino_sav.magic = MAGIC_DINO;
    atomic_write_file(SAV_DINO_PATH, &s_dino_sav, sizeof(s_dino_sav));
}

static void save_xo(void) {
    s_xo_sav.magic = MAGIC_XO;
    atomic_write_file(SAV_XO_PATH, &s_xo_sav, sizeof(s_xo_sav));
}

static void save_pong(void) {
    s_pong_sav.magic = MAGIC_PONG;
    atomic_write_file(SAV_PONG_PATH, &s_pong_sav, sizeof(s_pong_sav));
}

/* --------------------------------------------------------------------------
 * Forward Declarations
 * -------------------------------------------------------------------------- */
static void switch_view(game_view_t v);
static void stop_all_timers(void);
static void save_active_game(void);

static void on_hub_back(lv_event_t *e) {
    (void)e;
    save_active_game();
    ui_navigate(SCR_LAUNCHER);
}

static void on_game_back(lv_event_t *e) {
    (void)e;
    switch_view(VIEW_HUB);
}

/* --------------------------------------------------------------------------
 * GAME 1: PUZZLE BOX (5x5 Flow Connect, 6 verified solvable levels)
 * -------------------------------------------------------------------------- */
typedef struct {
    int8_t r;
    int8_t c;
} pz_pt_t;

typedef struct {
    pz_pt_t a;
    pz_pt_t b;
} pz_pair_t;

static const uint32_t s_pz_colors[PZ_PAIRS] = {
    COL_CYAN,
    COL_ORANGE,
    COL_AMBER,
    COL_PURPLE
};

/* All 6 levels verified with non-overlapping orthogonal solution paths */
static const pz_pair_t s_pz_levels[PZ_NUM_LEVELS][PZ_PAIRS] = {
    /* Lv 1:
     * C0:(0,0)-(1,0)-(2,0)-(3,0)
     * C1:(1,2)-(2,2)-(3,2)-(3,3)
     * C2:(0,4)-(1,4)-(2,4)
     * C3:(4,1)-(4,2)-(4,3)-(4,4) */
    { {{0,0},{3,0}}, {{1,2},{3,3}}, {{0,4},{2,4}}, {{4,1},{4,4}} },

    /* Lv 2:
     * C0:(0,0)-(0,1)-(0,2)-(0,3)-(0,4)
     * C1:(1,0)-(2,0)-(3,0)-(3,1)-(3,2)
     * C2:(1,2)-(1,3)-(1,4)
     * C3:(4,0)-(4,1)-(4,2)-(4,3)-(4,4)-(3,4)-(2,4) */
    { {{0,0},{0,4}}, {{1,0},{3,2}}, {{1,2},{1,4}}, {{4,0},{2,4}} },

    /* Lv 3:
     * C0:(0,0)-(0,1)-(0,2)-(1,2)-(2,2)
     * C1:(0,3)-(0,4)-(1,4)-(2,4)
     * C2:(1,0)-(2,0)-(3,0)-(4,0)-(4,1)
     * C3:(3,2)-(3,3)-(3,4) */
    { {{0,0},{2,2}}, {{0,3},{2,4}}, {{1,0},{4,1}}, {{3,2},{3,4}} },

    /* Lv 4:
     * C0:(0,0)-(1,0)-(2,0)-(3,0)-(4,0)
     * C1:(0,1)-(0,2)-(0,3)-(1,3)-(2,3)
     * C2:(1,1)-(2,1)-(3,1)-(3,2)
     * C3:(0,4)-(1,4)-(2,4)-(3,4)-(4,4)-(4,3)-(4,2) */
    { {{0,0},{4,0}}, {{0,1},{2,3}}, {{1,1},{3,2}}, {{0,4},{4,2}} },

    /* Lv 5:
     * C0:(0,2)-(0,3)-(0,4)-(1,4)-(2,4)-(3,4)-(4,4)
     * C1:(0,0)-(0,1)-(1,1)-(2,1)-(2,2)
     * C2:(1,0)-(2,0)-(3,0)-(4,0)-(4,1)
     * C3:(1,3)-(2,3)-(3,3)-(3,2)-(4,2) */
    { {{0,2},{4,4}}, {{0,0},{2,2}}, {{1,0},{4,1}}, {{1,3},{4,2}} },

    /* Lv 6:
     * C0:(0,0)-(1,0)-(1,1)-(1,2)-(0,2)-(0,3)
     * C1:(0,4)-(1,4)-(2,4)-(3,4)
     * C2:(2,0)-(3,0)-(4,0)-(4,1)-(4,2)
     * C3:(2,2)-(2,3)-(3,3)-(4,3)-(4,4) */
    { {{0,0},{0,3}}, {{0,4},{3,4}}, {{2,0},{4,2}}, {{2,2},{4,4}} }
};

static pz_pt_t   s_pz_paths[PZ_PAIRS][PZ_MAX_PATH];
static uint8_t   s_pz_len[PZ_PAIRS];
static int8_t    s_pz_active_col = -1;
static bool      s_pz_level_cleared = false;

static lv_obj_t *s_pz_board = NULL;
static lv_obj_t *s_pz_lbl_stat = NULL;
static lv_obj_t *s_pz_cells[PZ_GRID][PZ_GRID];
static lv_obj_t *s_pz_dots[PZ_GRID][PZ_GRID];
static lv_obj_t *s_pz_bar_h[PZ_GRID][PZ_GRID - 1];
static lv_obj_t *s_pz_bar_v[PZ_GRID - 1][PZ_GRID];

static int pz_endpoint_color(int r, int c) {
    uint8_t lv = s_pz_sav.level % PZ_NUM_LEVELS;
    for (int i = 0; i < PZ_PAIRS; i++) {
        if ((s_pz_levels[lv][i].a.r == r && s_pz_levels[lv][i].a.c == c) ||
            (s_pz_levels[lv][i].b.r == r && s_pz_levels[lv][i].b.c == c)) {
            return i;
        }
    }
    return -1;
}

static bool pz_pair_done(int col) {
    if (s_pz_len[col] < 2) return false;
    uint8_t lv = s_pz_sav.level % PZ_NUM_LEVELS;
    pz_pt_t first = s_pz_paths[col][0];
    pz_pt_t last  = s_pz_paths[col][s_pz_len[col] - 1];
    pz_pt_t a = s_pz_levels[lv][col].a;
    pz_pt_t b = s_pz_levels[lv][col].b;
    bool hit_a = (first.r == a.r && first.c == a.c) || (last.r == a.r && last.c == a.c);
    bool hit_b = (first.r == b.r && first.c == b.c) || (last.r == b.r && last.c == b.c);
    return hit_a && hit_b;
}

static void pz_reset_paths(void) {
    memset(s_pz_len, 0, sizeof(s_pz_len));
    s_pz_active_col = -1;
    s_pz_level_cleared = false;
}

static void pz_redraw(void) {
    if (!s_pz_board) return;

    /* Reset cell dots and hide connector bars */
    for (int r = 0; r < PZ_GRID; r++) {
        for (int c = 0; c < PZ_GRID; c++) {
            int ep = pz_endpoint_color(r, c);
            if (ep >= 0) {
                lv_obj_set_size(s_pz_dots[r][c], 28, 28);
                lv_obj_set_style_bg_color(s_pz_dots[r][c], lv_color_hex(s_pz_colors[ep]), 0);
                lv_obj_set_style_border_width(s_pz_dots[r][c],
                                              pz_pair_done(ep) ? 2 : 0, 0);
                lv_obj_set_style_border_color(s_pz_dots[r][c], lv_color_hex(COL_TEXT), 0);
            } else {
                lv_obj_set_size(s_pz_dots[r][c], 10, 10);
                lv_obj_set_style_bg_color(s_pz_dots[r][c], lv_color_hex(0x262C3A), 0);
                lv_obj_set_style_border_width(s_pz_dots[r][c], 0, 0);
            }
            lv_obj_align_to(s_pz_dots[r][c], s_pz_cells[r][c], LV_ALIGN_CENTER, 0, 0);
            lv_obj_set_style_bg_color(s_pz_cells[r][c], lv_color_hex(0x141821), 0);
        }
    }

    for (int r = 0; r < PZ_GRID; r++) {
        for (int c = 0; c < PZ_GRID - 1; c++) {
            lv_obj_add_flag(s_pz_bar_h[r][c], LV_OBJ_FLAG_HIDDEN);
        }
    }
    for (int r = 0; r < PZ_GRID - 1; r++) {
        for (int c = 0; c < PZ_GRID; c++) {
            lv_obj_add_flag(s_pz_bar_v[r][c], LV_OBJ_FLAG_HIDDEN);
        }
    }

    /* Draw active paths */
    int done_cnt = 0;
    for (int col = 0; col < PZ_PAIRS; col++) {
        uint32_t hex = s_pz_colors[col];
        if (pz_pair_done(col)) done_cnt++;

        for (int i = 0; i < s_pz_len[col]; i++) {
            int r = s_pz_paths[col][i].r;
            int c = s_pz_paths[col][i].c;
            if (pz_endpoint_color(r, c) < 0) {
                lv_obj_set_size(s_pz_dots[r][c], 16, 16);
                lv_obj_set_style_bg_color(s_pz_dots[r][c], lv_color_hex(hex), 0);
                lv_obj_align_to(s_pz_dots[r][c], s_pz_cells[r][c], LV_ALIGN_CENTER, 0, 0);
            }
            if (i > 0) {
                int pr = s_pz_paths[col][i - 1].r;
                int pc = s_pz_paths[col][i - 1].c;
                if (pr == r && abs(pc - c) == 1) {
                    int mc = (pc < c) ? pc : c;
                    lv_obj_set_style_bg_color(s_pz_bar_h[r][mc], lv_color_hex(hex), 0);
                    lv_obj_remove_flag(s_pz_bar_h[r][mc], LV_OBJ_FLAG_HIDDEN);
                } else if (pc == c && abs(pr - r) == 1) {
                    int mr = (pr < r) ? pr : r;
                    lv_obj_set_style_bg_color(s_pz_bar_v[mr][c], lv_color_hex(hex), 0);
                    lv_obj_remove_flag(s_pz_bar_v[mr][c], LV_OBJ_FLAG_HIDDEN);
                }
            }
        }
    }

    if (s_pz_lbl_stat) {
        if (done_cnt == PZ_PAIRS) {
            lv_label_set_text(s_pz_lbl_stat, "CLEAR!");
            lv_obj_set_style_text_color(s_pz_lbl_stat, lv_color_hex(COL_GREEN), 0);
            if (!s_pz_level_cleared) {
                s_pz_level_cleared = true;
                s_pz_sav.cleared++;
                save_puzzle();
                hw_motor_pulse(60);
            }
        } else {
            char buf[16];
            snprintf(buf, sizeof(buf), "%d/%d", done_cnt, PZ_PAIRS);
            lv_label_set_text(s_pz_lbl_stat, buf);
            lv_obj_set_style_text_color(s_pz_lbl_stat, lv_color_hex(COL_GREEN), 0);
        }
    }
}

static bool pz_cell_from_point(int *out_r, int *out_c) {
    lv_indev_t *indev = lv_indev_active();
    if (!indev || !s_pz_board) return false;
    lv_point_t pt;
    lv_indev_get_point(indev, &pt);

    lv_area_t area;
    lv_obj_get_coords(s_pz_board, &area);
    int rx = (int)(pt.x - area.x1) - PZ_PAD;
    int ry = (int)(pt.y - area.y1) - PZ_PAD;
    if (rx < 0 || ry < 0) return false;

    int c = rx / PZ_STEP;
    int r = ry / PZ_STEP;
    if (r < 0 || r >= PZ_GRID || c < 0 || c >= PZ_GRID) return false;

    *out_r = r;
    *out_c = c;
    return true;
}

static void pz_step_to_cell(int r, int c) {
    if (s_pz_active_col < 0 || s_pz_active_col >= PZ_PAIRS) return;
    int col = s_pz_active_col;
    uint8_t len = s_pz_len[col];
    if (len == 0) return;

    pz_pt_t last = s_pz_paths[col][len - 1];
    if (last.r == r && last.c == c) return;

    /* Require orthogonal adjacency */
    if (abs((int)last.r - r) + abs((int)last.c - c) != 1) return;

    /* Backtrack if moving onto previous cell */
    if (len >= 2 && s_pz_paths[col][len - 2].r == r && s_pz_paths[col][len - 2].c == c) {
        s_pz_len[col]--;
        pz_redraw();
        return;
    }

    /* Block crossing another color's endpoint */
    int ep = pz_endpoint_color(r, c);
    if (ep >= 0 && ep != col) return;

    /* Do not extend past already-completed matching endpoint */
    if (pz_pair_done(col)) return;

    /* Prevent self-loop */
    for (int i = 0; i < len; i++) {
        if (s_pz_paths[col][i].r == r && s_pz_paths[col][i].c == c) return;
    }

    /* Clear any other color's path occupying this cell */
    for (int k = 0; k < PZ_PAIRS; k++) {
        if (k == col) continue;
        for (int i = 0; i < s_pz_len[k]; i++) {
            if (s_pz_paths[k][i].r == r && s_pz_paths[k][i].c == c) {
                s_pz_len[k] = 0;
                break;
            }
        }
    }

    if (len < PZ_MAX_PATH) {
        s_pz_paths[col][len].r = (int8_t)r;
        s_pz_paths[col][len].c = (int8_t)c;
        s_pz_len[col]++;
        pz_redraw();
    }
}

static void on_pz_board_event(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    int r = 0, c = 0;

    if (code == LV_EVENT_PRESSED) {
        if (!pz_cell_from_point(&r, &c)) return;
        int ep = pz_endpoint_color(r, c);
        if (ep >= 0) {
            /* Start (or restart) this color's path */
            s_pz_active_col = (int8_t)ep;
            s_pz_paths[ep][0].r = (int8_t)r;
            s_pz_paths[ep][0].c = (int8_t)c;
            s_pz_len[ep] = 1;
            pz_redraw();
        } else if (s_pz_active_col >= 0) {
            /* Tap adjacent cell to draw without dragging */
            pz_step_to_cell(r, c);
        }
    } else if (code == LV_EVENT_PRESSING) {
        if (s_pz_active_col < 0) return;
        if (!pz_cell_from_point(&r, &c)) return;
        pz_step_to_cell(r, c);
    }
}

static void on_pz_reset(lv_event_t *e) {
    (void)e;
    pz_reset_paths();
    pz_redraw();
}

static void on_pz_next(lv_event_t *e) {
    (void)e;
    s_pz_sav.level = (uint8_t)((s_pz_sav.level + 1) % PZ_NUM_LEVELS);
    save_puzzle();
    switch_view(VIEW_PUZZLE);
}

static void build_puzzle_view(void) {
    char title[16];
    snprintf(title, sizeof(title), "Lv. %d", (int)s_pz_sav.level + 1);
    watch_create_header(s_root, LV_SYMBOL_LEFT " Games", on_game_back,
                        title, "0/4", &s_pz_lbl_stat);

    pz_reset_paths();

    s_pz_board = lv_obj_create(s_root);
    lv_obj_set_size(s_pz_board, PZ_BOARD_SZ, PZ_BOARD_SZ);
    lv_obj_align(s_pz_board, LV_ALIGN_TOP_MID, 0, 78);
    lv_obj_set_style_bg_color(s_pz_board, lv_color_hex(0x0B0D12), 0);
    lv_obj_set_style_bg_opa(s_pz_board, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_pz_board, 1, 0);
    lv_obj_set_style_border_color(s_pz_board, lv_color_hex(0x222733), 0);
    lv_obj_set_style_radius(s_pz_board, 22, 0);
    lv_obj_set_style_pad_all(s_pz_board, 0, 0);
    lv_obj_remove_flag(s_pz_board, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_pz_board, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_pz_board, on_pz_board_event, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s_pz_board, on_pz_board_event, LV_EVENT_PRESSING, NULL);

    /* Layer 1: Cell backgrounds */
    for (int r = 0; r < PZ_GRID; r++) {
        for (int c = 0; c < PZ_GRID; c++) {
            lv_obj_t *cell = lv_obj_create(s_pz_board);
            lv_obj_set_size(cell, PZ_CELL_SZ, PZ_CELL_SZ);
            lv_obj_set_pos(cell, PZ_PAD + c * PZ_STEP, PZ_PAD + r * PZ_STEP);
            lv_obj_set_style_bg_color(cell, lv_color_hex(0x141821), 0);
            lv_obj_set_style_bg_opa(cell, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(cell, 0, 0);
            lv_obj_set_style_radius(cell, 12, 0);
            lv_obj_set_style_pad_all(cell, 0, 0);
            lv_obj_remove_flag(cell, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            s_pz_cells[r][c] = cell;
        }
    }

    /* Layer 2: Horizontal & Vertical solid connector bars */
    for (int r = 0; r < PZ_GRID; r++) {
        for (int c = 0; c < PZ_GRID - 1; c++) {
            lv_obj_t *bar = lv_obj_create(s_pz_board);
            lv_obj_set_size(bar, PZ_STEP, 14);
            lv_obj_set_pos(bar,
                           PZ_PAD + c * PZ_STEP + PZ_CELL_SZ / 2,
                           PZ_PAD + r * PZ_STEP + (PZ_CELL_SZ - 14) / 2);
            lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(bar, 0, 0);
            lv_obj_set_style_radius(bar, 7, 0);
            lv_obj_set_style_pad_all(bar, 0, 0);
            lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            s_pz_bar_h[r][c] = bar;
        }
    }
    for (int r = 0; r < PZ_GRID - 1; r++) {
        for (int c = 0; c < PZ_GRID; c++) {
            lv_obj_t *bar = lv_obj_create(s_pz_board);
            lv_obj_set_size(bar, 14, PZ_STEP);
            lv_obj_set_pos(bar,
                           PZ_PAD + c * PZ_STEP + (PZ_CELL_SZ - 14) / 2,
                           PZ_PAD + r * PZ_STEP + PZ_CELL_SZ / 2);
            lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(bar, 0, 0);
            lv_obj_set_style_radius(bar, 7, 0);
            lv_obj_set_style_pad_all(bar, 0, 0);
            lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            s_pz_bar_v[r][c] = bar;
        }
    }

    /* Layer 3: Endpoint dots / center pips */
    for (int r = 0; r < PZ_GRID; r++) {
        for (int c = 0; c < PZ_GRID; c++) {
            lv_obj_t *dot = lv_obj_create(s_pz_board);
            lv_obj_set_size(dot, 10, 10);
            lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(dot, 0, 0);
            lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_pad_all(dot, 0, 0);
            lv_obj_remove_flag(dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            s_pz_dots[r][c] = dot;
        }
    }

    pz_redraw();

    /* Bottom action pills (Safe Zone: x >= 48, bottom margin >= 28) */
    lv_obj_t *btn_rst = watch_create_pill_btn(s_root, "Reset", COL_CARD2, 138, 48, on_pz_reset);
    lv_obj_align(btn_rst, LV_ALIGN_TOP_MID, -76, 404);

    lv_obj_t *btn_nxt = watch_create_pill_btn(s_root, "Next Lv " LV_SYMBOL_RIGHT, COL_GREEN, 138, 48, on_pz_next);
    lv_obj_align(btn_nxt, LV_ALIGN_TOP_MID, 76, 404);
}

/* --------------------------------------------------------------------------
 * GAME 2: DINO RUNNER (30Hz lv_timer_t)
 * -------------------------------------------------------------------------- */
static lv_timer_t *s_dino_timer = NULL;
static lv_obj_t   *s_dino_arena = NULL;
static lv_obj_t   *s_dino_char = NULL;
static lv_obj_t   *s_dino_obs[DINO_OBS_COUNT];
static lv_obj_t   *s_dino_lbl_score = NULL;
static lv_obj_t   *s_dino_lbl_hi = NULL;
static lv_obj_t   *s_dino_lbl_hint = NULL;

static bool     s_dino_running = false;
static bool     s_dino_alive = true;
static float    s_dino_y = 0.0f;
static float    s_dino_vy = 0.0f;
static float    s_obs_x[DINO_OBS_COUNT];
static int      s_obs_h[DINO_OBS_COUNT];
static float    s_dino_score_f = 0.0f;
static uint32_t s_dino_score = 0;

static void dino_update_hi_label(void) {
    if (!s_dino_lbl_hi) return;
    char buf[20];
    snprintf(buf, sizeof(buf), "HI %lu", (unsigned long)s_dino_sav.high_score);
    lv_label_set_text(s_dino_lbl_hi, buf);
}

static void dino_reset_state(void) {
    s_dino_y = (float)(DINO_GROUND_Y - DINO_H);
    s_dino_vy = 0.0f;
    s_dino_score_f = 0.0f;
    s_dino_score = 0;
    s_dino_alive = true;
    s_obs_x[0] = (float)(DINO_ARENA_W + 40);
    s_obs_h[0] = 38;
    s_obs_x[1] = (float)(DINO_ARENA_W + 250);
    s_obs_h[1] = 30;

    if (s_dino_char) {
        lv_obj_set_pos(s_dino_char, DINO_X, (int32_t)s_dino_y);
        lv_obj_set_style_bg_color(s_dino_char, lv_color_hex(COL_GREEN), 0);
    }
    for (int i = 0; i < DINO_OBS_COUNT; i++) {
        if (s_dino_obs[i]) {
            lv_obj_set_size(s_dino_obs[i], 22, s_obs_h[i]);
            lv_obj_set_pos(s_dino_obs[i], (int32_t)s_obs_x[i], DINO_GROUND_Y - s_obs_h[i]);
        }
    }
    if (s_dino_lbl_score) lv_label_set_text(s_dino_lbl_score, "0000");
    if (s_dino_lbl_hint) {
        lv_label_set_text(s_dino_lbl_hint, "Tap anywhere to JUMP");
        lv_obj_set_style_text_color(s_dino_lbl_hint, lv_color_hex(COL_SUB), 0);
    }
}

static void dino_timer_cb(lv_timer_t *t) {
    (void)t;
    if (!s_dino_arena || !s_dino_running || !s_dino_alive) return;

    /* Gravity & jump integration */
    s_dino_vy += 1.45f;
    s_dino_y += s_dino_vy;
    float floor_y = (float)(DINO_GROUND_Y - DINO_H);
    if (s_dino_y >= floor_y) {
        s_dino_y = floor_y;
        s_dino_vy = 0.0f;
    }
    lv_obj_set_y(s_dino_char, (int32_t)s_dino_y);

    /* Scrolling speed scales gently with score */
    float speed = 5.5f + (s_dino_score_f * 0.008f);
    if (speed > 11.5f) speed = 11.5f;

    for (int i = 0; i < DINO_OBS_COUNT; i++) {
        s_obs_x[i] -= speed;
        if (s_obs_x[i] < -26.0f) {
            float other_x = s_obs_x[1 - i];
            float min_spawn = other_x + 190.0f;
            if (min_spawn < (float)(DINO_ARENA_W + 20)) min_spawn = (float)(DINO_ARENA_W + 20);
            s_obs_x[i] = min_spawn + (float)(rand() % 90);
            s_obs_h[i] = 28 + (rand() % 22);
            lv_obj_set_size(s_dino_obs[i], 22, s_obs_h[i]);
        }
        int32_t oy = DINO_GROUND_Y - s_obs_h[i];
        lv_obj_set_pos(s_dino_obs[i], (int32_t)s_obs_x[i], oy);

        /* Forgiving AABB collision */
        int32_t dx1 = DINO_X + 4;
        int32_t dx2 = DINO_X + DINO_W - 4;
        int32_t dy1 = (int32_t)s_dino_y + 4;
        int32_t dy2 = (int32_t)s_dino_y + DINO_H - 2;
        int32_t ox1 = (int32_t)s_obs_x[i] + 2;
        int32_t ox2 = (int32_t)s_obs_x[i] + 20;
        if (dx1 < ox2 && dx2 > ox1 && dy2 > oy && dy1 < DINO_GROUND_Y) {
            s_dino_alive = false;
            s_dino_running = false;
            lv_obj_set_style_bg_color(s_dino_char, lv_color_hex(COL_RED), 0);
            if (s_dino_lbl_hint) {
                lv_label_set_text(s_dino_lbl_hint, "GAME OVER  -  Tap to Retry");
                lv_obj_set_style_text_color(s_dino_lbl_hint, lv_color_hex(COL_ORANGE), 0);
            }
            if (s_dino_score > s_dino_sav.high_score) {
                s_dino_sav.high_score = s_dino_score;
                dino_update_hi_label();
            }
            save_dino();
            hw_motor_pulse(80);
            if (s_dino_timer) {
                lv_timer_delete(s_dino_timer);
                s_dino_timer = NULL;
            }
            return;
        }
    }

    /* Update score only when integer changes */
    s_dino_score_f += 0.35f;
    uint32_t ns = (uint32_t)s_dino_score_f;
    if (ns != s_dino_score) {
        s_dino_score = ns;
        if (s_dino_lbl_score) {
            char buf[16];
            snprintf(buf, sizeof(buf), "%04lu", (unsigned long)s_dino_score);
            lv_label_set_text(s_dino_lbl_score, buf);
        }
        if (s_dino_score > s_dino_sav.high_score) {
            s_dino_sav.high_score = s_dino_score;
            dino_update_hi_label();
        }
    }
}

static void on_dino_tap(lv_event_t *e) {
    (void)e;
    if (!s_dino_running) {
        dino_reset_state();
        s_dino_running = true;
        if (!s_dino_timer) {
            s_dino_timer = lv_timer_create(dino_timer_cb, 33, NULL);
        }
        return;
    }
    float floor_y = (float)(DINO_GROUND_Y - DINO_H);
    if (s_dino_y >= floor_y - 2.0f) {
        s_dino_vy = -16.0f;
    }
}

static void build_dino_view(void) {
    char hi_buf[20];
    snprintf(hi_buf, sizeof(hi_buf), "HI %lu", (unsigned long)s_dino_sav.high_score);
    watch_create_header(s_root, LV_SYMBOL_LEFT " Games", on_game_back,
                        "Dino", hi_buf, &s_dino_lbl_hi);
    if (s_dino_lbl_hi) {
        lv_obj_set_style_text_color(s_dino_lbl_hi, lv_color_hex(COL_AMBER), 0);
    }

    s_dino_arena = lv_obj_create(s_root);
    lv_obj_set_size(s_dino_arena, DINO_ARENA_W, DINO_ARENA_H);
    lv_obj_align(s_dino_arena, LV_ALIGN_TOP_MID, 0, 74);
    lv_obj_set_style_bg_color(s_dino_arena, lv_color_hex(0x0B0D12), 0);
    lv_obj_set_style_bg_opa(s_dino_arena, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_dino_arena, 1, 0);
    lv_obj_set_style_border_color(s_dino_arena, lv_color_hex(0x222733), 0);
    lv_obj_set_style_radius(s_dino_arena, 20, 0);
    lv_obj_set_style_pad_all(s_dino_arena, 0, 0);
    lv_obj_remove_flag(s_dino_arena, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_dino_arena, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_dino_arena, on_dino_tap, LV_EVENT_PRESSED, NULL);

    lv_obj_t *ground = lv_obj_create(s_dino_arena);
    lv_obj_set_size(ground, DINO_ARENA_W, 3);
    lv_obj_set_pos(ground, 0, DINO_GROUND_Y);
    lv_obj_set_style_bg_color(ground, lv_color_hex(0x384152), 0);
    lv_obj_set_style_bg_opa(ground, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(ground, 0, 0);
    lv_obj_remove_flag(ground, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    s_dino_char = lv_obj_create(s_dino_arena);
    lv_obj_set_size(s_dino_char, DINO_W, DINO_H);
    lv_obj_set_style_bg_color(s_dino_char, lv_color_hex(COL_GREEN), 0);
    lv_obj_set_style_bg_opa(s_dino_char, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_dino_char, 0, 0);
    lv_obj_set_style_radius(s_dino_char, 8, 0);
    lv_obj_remove_flag(s_dino_char, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < DINO_OBS_COUNT; i++) {
        lv_obj_t *obs = lv_obj_create(s_dino_arena);
        lv_obj_set_size(obs, 22, 38);
        lv_obj_set_style_bg_color(obs, lv_color_hex(i == 0 ? COL_ORANGE : COL_PINK), 0);
        lv_obj_set_style_bg_opa(obs, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(obs, 0, 0);
        lv_obj_set_style_radius(obs, 6, 0);
        lv_obj_remove_flag(obs, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        s_dino_obs[i] = obs;
    }

    s_dino_lbl_score = lv_label_create(s_dino_arena);
    lv_label_set_text(s_dino_lbl_score, "0000");
    lv_obj_set_style_text_color(s_dino_lbl_score, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(s_dino_lbl_score, &lv_font_montserrat_28, 0);
    lv_obj_align(s_dino_lbl_score, LV_ALIGN_TOP_RIGHT, -18, 16);

    s_dino_lbl_hint = lv_label_create(s_dino_arena);
    lv_label_set_text(s_dino_lbl_hint, "Tap anywhere to START");
    lv_obj_set_style_text_color(s_dino_lbl_hint, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(s_dino_lbl_hint, &lv_font_montserrat_14, 0);
    lv_obj_align(s_dino_lbl_hint, LV_ALIGN_BOTTOM_MID, 0, -20);

    s_dino_running = false;
    dino_reset_state();
    if (s_dino_lbl_hint) lv_label_set_text(s_dino_lbl_hint, "Tap anywhere to START");
}

/* --------------------------------------------------------------------------
 * GAME 3: XO (Tic-Tac-Toe vs Smart AI, mid-game save/resume)
 * -------------------------------------------------------------------------- */
static lv_timer_t *s_xo_ai_timer = NULL;
static lv_obj_t   *s_xo_btns[9];
static lv_obj_t   *s_xo_lbls[9];
static lv_obj_t   *s_xo_lbl_stat = NULL;
static lv_obj_t   *s_xo_lbl_turn = NULL;

static const uint8_t s_xo_lines[8][3] = {
    {0,1,2}, {3,4,5}, {6,7,8},
    {0,3,6}, {1,4,7}, {2,5,8},
    {0,4,8}, {2,4,6}
};

static int xo_check_winner(const uint8_t b[9]) {
    for (int i = 0; i < 8; i++) {
        uint8_t a = b[s_xo_lines[i][0]];
        if (a != 0 && a == b[s_xo_lines[i][1]] && a == b[s_xo_lines[i][2]]) {
            return (int)a;
        }
    }
    for (int i = 0; i < 9; i++) {
        if (b[i] == 0) return 0;
    }
    return 3; /* draw */
}

static int xo_find_winning_move(const uint8_t b[9], uint8_t player) {
    uint8_t tmp[9];
    memcpy(tmp, b, 9);
    for (int i = 0; i < 9; i++) {
        if (tmp[i] != 0) continue;
        tmp[i] = player;
        int w = xo_check_winner(tmp);
        tmp[i] = 0;
        if (w == (int)player) return i;
    }
    return -1;
}

static int xo_pick_ai_move(void) {
    int mv = xo_find_winning_move(s_xo_sav.board, 2); /* win */
    if (mv >= 0) return mv;
    mv = xo_find_winning_move(s_xo_sav.board, 1);     /* block */
    if (mv >= 0) return mv;
    if (s_xo_sav.board[4] == 0) return 4;             /* center */
    static const int corners[4] = {0, 2, 6, 8};
    for (int i = 0; i < 4; i++) {
        if (s_xo_sav.board[corners[i]] == 0) return corners[i];
    }
    for (int i = 0; i < 9; i++) {
        if (s_xo_sav.board[i] == 0) return i;
    }
    return -1;
}

static void xo_refresh_ui(void) {
    for (int i = 0; i < 9; i++) {
        if (!s_xo_lbls[i]) continue;
        if (s_xo_sav.board[i] == 1) {
            lv_label_set_text(s_xo_lbls[i], "X");
            lv_obj_set_style_text_color(s_xo_lbls[i], lv_color_hex(COL_CYAN), 0);
        } else if (s_xo_sav.board[i] == 2) {
            lv_label_set_text(s_xo_lbls[i], "O");
            lv_obj_set_style_text_color(s_xo_lbls[i], lv_color_hex(COL_ORANGE), 0);
        } else {
            lv_label_set_text(s_xo_lbls[i], "");
        }
    }
    if (s_xo_lbl_stat) {
        char buf[24];
        snprintf(buf, sizeof(buf), "W:%u D:%u", (unsigned)s_xo_sav.wins, (unsigned)s_xo_sav.draws);
        lv_label_set_text(s_xo_lbl_stat, buf);
    }
    if (s_xo_lbl_turn) {
        if (s_xo_sav.state == 1) {
            lv_label_set_text(s_xo_lbl_turn, "YOU WIN!");
            lv_obj_set_style_text_color(s_xo_lbl_turn, lv_color_hex(COL_GREEN), 0);
        } else if (s_xo_sav.state == 2) {
            lv_label_set_text(s_xo_lbl_turn, "AI WINS!");
            lv_obj_set_style_text_color(s_xo_lbl_turn, lv_color_hex(COL_ORANGE), 0);
        } else if (s_xo_sav.state == 3) {
            lv_label_set_text(s_xo_lbl_turn, "DRAW!");
            lv_obj_set_style_text_color(s_xo_lbl_turn, lv_color_hex(COL_AMBER), 0);
        } else if (s_xo_sav.turn == 1) {
            lv_label_set_text(s_xo_lbl_turn, "Your turn (X)");
            lv_obj_set_style_text_color(s_xo_lbl_turn, lv_color_hex(COL_CYAN), 0);
        } else {
            lv_label_set_text(s_xo_lbl_turn, "AI turn (O)...");
            lv_obj_set_style_text_color(s_xo_lbl_turn, lv_color_hex(COL_SUB), 0);
        }
    }
}

static void xo_finish_check(void) {
    int res = xo_check_winner(s_xo_sav.board);
    if (res > 0) {
        s_xo_sav.state = (uint8_t)res;
        if (res == 1) s_xo_sav.wins++;
        else if (res == 2) s_xo_sav.losses++;
        else if (res == 3) s_xo_sav.draws++;
        hw_motor_pulse(res == 1 ? 50 : 30);
    }
}

static void xo_ai_timer_cb(lv_timer_t *t) {
    (void)t;
    s_xo_ai_timer = NULL;
    if (s_xo_sav.state != 0 || s_xo_sav.turn != 2) return;
    int mv = xo_pick_ai_move();
    if (mv >= 0) {
        s_xo_sav.board[mv] = 2;
        s_xo_sav.turn = 1;
        xo_finish_check();
        save_xo();
        xo_refresh_ui();
    }
}

static void on_xo_cell_click(lv_event_t *e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= 9) return;
    if (s_xo_sav.state != 0 || s_xo_sav.turn != 1) return;
    if (s_xo_sav.board[idx] != 0) return;

    s_xo_sav.board[idx] = 1;
    s_xo_sav.turn = 2;
    xo_finish_check();
    save_xo();
    xo_refresh_ui();

    if (s_xo_sav.state == 0 && !s_xo_ai_timer) {
        s_xo_ai_timer = lv_timer_create(xo_ai_timer_cb, 220, NULL);
        if (s_xo_ai_timer) lv_timer_set_repeat_count(s_xo_ai_timer, 1);
    }
}

static void on_xo_new(lv_event_t *e) {
    (void)e;
    if (s_xo_ai_timer) {
        lv_timer_delete(s_xo_ai_timer);
        s_xo_ai_timer = NULL;
    }
    memset(s_xo_sav.board, 0, sizeof(s_xo_sav.board));
    s_xo_sav.turn = 1;
    s_xo_sav.state = 0;
    save_xo();
    xo_refresh_ui();
}

static void build_xo_view(void) {
    char stat[24];
    snprintf(stat, sizeof(stat), "W:%u D:%u", (unsigned)s_xo_sav.wins, (unsigned)s_xo_sav.draws);
    watch_create_header(s_root, LV_SYMBOL_LEFT " Games", on_game_back,
                        "XO", stat, &s_xo_lbl_stat);

    s_xo_lbl_turn = lv_label_create(s_root);
    lv_label_set_text(s_xo_lbl_turn, "Your turn (X)");
    lv_obj_set_style_text_font(s_xo_lbl_turn, &lv_font_montserrat_16, 0);
    lv_obj_align(s_xo_lbl_turn, LV_ALIGN_TOP_MID, 0, 74);

    const int cell = 84;
    const int gap = 12;
    const int grid_w = cell * 3 + gap * 2;
    const int start_x = (WATCH_DISP_W - grid_w) / 2;
    const int start_y = 104;

    for (int i = 0; i < 9; i++) {
        int r = i / 3;
        int c = i % 3;
        lv_obj_t *b = lv_button_create(s_root);
        lv_obj_set_size(b, cell, cell);
        lv_obj_set_pos(b, start_x + c * (cell + gap), start_y + r * (cell + gap));
        lv_obj_set_style_bg_color(b, lv_color_hex(COL_CARD), 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(b, 0, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_style_radius(b, 20, 0);
        lv_obj_set_style_pad_all(b, 0, 0);
        lv_obj_add_event_cb(b, on_xo_cell_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *lbl = lv_label_create(b);
        lv_label_set_text(lbl, "");
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_48, 0);
        lv_obj_center(lbl);

        s_xo_btns[i] = b;
        s_xo_lbls[i] = lbl;
    }

    xo_refresh_ui();

    /* Resume AI turn cleanly if user exited mid-AI-turn */
    if (s_xo_sav.state == 0 && s_xo_sav.turn == 2 && !s_xo_ai_timer) {
        s_xo_ai_timer = lv_timer_create(xo_ai_timer_cb, 260, NULL);
        if (s_xo_ai_timer) lv_timer_set_repeat_count(s_xo_ai_timer, 1);
    }

    lv_obj_t *btn_new = watch_create_pill_btn(s_root, "New Game", COL_CARD2, 190, 48, on_xo_new);
    lv_obj_align(btn_new, LV_ALIGN_TOP_MID, 0, 404);
}

/* --------------------------------------------------------------------------
 * GAME 4: PONG (Touch Drag OR QMI8658 Tilt, 30Hz lv_timer_t)
 * -------------------------------------------------------------------------- */
static lv_timer_t *s_pong_timer = NULL;
static lv_obj_t   *s_pong_arena = NULL;
static lv_obj_t   *s_pong_pad_p = NULL;
static lv_obj_t   *s_pong_pad_c = NULL;
static lv_obj_t   *s_pong_ball = NULL;
static lv_obj_t   *s_pong_lbl_score = NULL;
static lv_obj_t   *s_pong_lbl_hi = NULL;
static lv_obj_t   *s_pong_btn_mode = NULL;
static lv_obj_t   *s_pong_lbl_mode = NULL;

static float    s_px = (PONG_ARENA_W - PONG_PAD_W) * 0.5f;
static float    s_cx = (PONG_ARENA_W - PONG_CPU_W) * 0.5f;
static float    s_bx = (PONG_ARENA_W - PONG_BALL_SZ) * 0.5f;
static float    s_by = (PONG_ARENA_H - PONG_BALL_SZ) * 0.5f;
static float    s_bvx = 3.6f;
static float    s_bvy = -4.2f;
static uint32_t s_p_score = 0;
static uint32_t s_c_score = 0;

static void pong_update_labels(void) {
    if (s_pong_lbl_score) {
        char buf[24];
        snprintf(buf, sizeof(buf), "%lu - %lu", (unsigned long)s_p_score, (unsigned long)s_c_score);
        lv_label_set_text(s_pong_lbl_score, buf);
    }
    if (s_pong_lbl_hi) {
        char buf[20];
        snprintf(buf, sizeof(buf), "HI %lu", (unsigned long)s_pong_sav.high_score);
        lv_label_set_text(s_pong_lbl_hi, buf);
    }
}

static void pong_serve_ball(int dir_y) {
    s_bx = (PONG_ARENA_W - PONG_BALL_SZ) * 0.5f;
    s_by = (PONG_ARENA_H - PONG_BALL_SZ) * 0.5f;
    s_bvx = ((rand() & 1) ? 1.0f : -1.0f) * (3.0f + (float)(rand() % 15) * 0.1f);
    s_bvy = (dir_y >= 0 ? 1.0f : -1.0f) * 4.2f;
}

static void pong_timer_cb(lv_timer_t *t) {
    (void)t;
    if (!s_pong_arena) return;

    /* Tilt control via QMI8658 */
    if (s_pong_sav.tilt_mode) {
        float ax = 0.0f, ay = 0.0f;
        hw_imu_get_tilt(&ax, &ay);
        if (fabsf(ax) > 0.05f) {
            s_px += ax * 14.0f;
            if (s_px < 4.0f) s_px = 4.0f;
            if (s_px > (float)(PONG_ARENA_W - PONG_PAD_W - 4)) {
                s_px = (float)(PONG_ARENA_W - PONG_PAD_W - 4);
            }
            lv_obj_set_x(s_pong_pad_p, (int32_t)s_px);
        }
    }

    /* Move ball */
    s_bx += s_bvx;
    s_by += s_bvy;

    if (s_bx <= 2.0f) {
        s_bx = 2.0f;
        s_bvx = fabsf(s_bvx);
    } else if (s_bx >= (float)(PONG_ARENA_W - PONG_BALL_SZ - 2)) {
        s_bx = (float)(PONG_ARENA_W - PONG_BALL_SZ - 2);
        s_bvx = -fabsf(s_bvx);
    }

    /* CPU paddle tracks ball */
    float cpu_center = s_cx + PONG_CPU_W * 0.5f;
    float ball_center = s_bx + PONG_BALL_SZ * 0.5f;
    float cpu_speed = 3.5f + (s_p_score > 10 ? 1.5f : (float)s_p_score * 0.15f);
    if (ball_center > cpu_center + 6.0f) s_cx += cpu_speed;
    else if (ball_center < cpu_center - 6.0f) s_cx -= cpu_speed;
    if (s_cx < 4.0f) s_cx = 4.0f;
    if (s_cx > (float)(PONG_ARENA_W - PONG_CPU_W - 4)) {
        s_cx = (float)(PONG_ARENA_W - PONG_CPU_W - 4);
    }
    lv_obj_set_x(s_pong_pad_c, (int32_t)s_cx);

    /* Top CPU paddle collision */
    if (s_bvy < 0.0f &&
        s_by <= (float)(PONG_TOP_Y + PONG_PAD_H) &&
        s_by >= (float)PONG_TOP_Y - 4.0f &&
        s_bx + PONG_BALL_SZ >= s_cx &&
        s_bx <= s_cx + PONG_CPU_W) {
        float off = (ball_center - cpu_center) / (PONG_CPU_W * 0.5f);
        s_bvx = off * 5.2f;
        s_bvy = fabsf(s_bvy) + 0.12f;
        if (s_bvy > 7.2f) s_bvy = 7.2f;
        s_by = (float)(PONG_TOP_Y + PONG_PAD_H + 1);
    }

    /* Bottom Player paddle collision */
    float p_center = s_px + PONG_PAD_W * 0.5f;
    if (s_bvy > 0.0f &&
        s_by + PONG_BALL_SZ >= (float)PONG_BOT_Y &&
        s_by + PONG_BALL_SZ <= (float)(PONG_BOT_Y + PONG_PAD_H + 6) &&
        s_bx + PONG_BALL_SZ >= s_px &&
        s_bx <= s_px + PONG_PAD_W) {
        float off = (ball_center - p_center) / (PONG_PAD_W * 0.5f);
        s_bvx = off * 5.6f;
        s_bvy = -(fabsf(s_bvy) + 0.12f);
        if (s_bvy < -7.2f) s_bvy = -7.2f;
        s_by = (float)(PONG_BOT_Y - PONG_BALL_SZ - 1);
        hw_motor_pulse(12);
    }

    /* Scoring */
    if (s_by < -PONG_BALL_SZ) {
        s_p_score++;
        if (s_p_score > s_pong_sav.high_score) {
            s_pong_sav.high_score = s_p_score;
        }
        pong_update_labels();
        save_pong();
        hw_motor_pulse(30);
        pong_serve_ball(1);
    } else if (s_by > (float)PONG_ARENA_H) {
        s_c_score++;
        pong_update_labels();
        hw_motor_pulse(55);
        pong_serve_ball(-1);
    }

    lv_obj_set_pos(s_pong_ball, (int32_t)s_bx, (int32_t)s_by);
}

static void on_pong_touch(lv_event_t *e) {
    (void)e;
    if (s_pong_sav.tilt_mode || !s_pong_arena) return;
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t pt;
    lv_indev_get_point(indev, &pt);
    lv_area_t area;
    lv_obj_get_coords(s_pong_arena, &area);
    float rx = (float)(pt.x - area.x1) - PONG_PAD_W * 0.5f;
    if (rx < 4.0f) rx = 4.0f;
    if (rx > (float)(PONG_ARENA_W - PONG_PAD_W - 4)) {
        rx = (float)(PONG_ARENA_W - PONG_PAD_W - 4);
    }
    s_px = rx;
    lv_obj_set_x(s_pong_pad_p, (int32_t)s_px);
}

static void on_pong_mode_toggle(lv_event_t *e) {
    (void)e;
    s_pong_sav.tilt_mode = s_pong_sav.tilt_mode ? 0 : 1;
    save_pong();
    if (s_pong_lbl_mode) {
        lv_label_set_text(s_pong_lbl_mode, s_pong_sav.tilt_mode ? "Mode: Tilt" : "Mode: Touch");
    }
    if (s_pong_btn_mode) {
        lv_obj_set_style_bg_color(s_pong_btn_mode,
                                  lv_color_hex(s_pong_sav.tilt_mode ? COL_PURPLE : COL_CARD2), 0);
    }
}

static void on_pong_reset(lv_event_t *e) {
    (void)e;
    s_p_score = 0;
    s_c_score = 0;
    pong_serve_ball(-1);
    pong_update_labels();
}

static void build_pong_view(void) {
    s_p_score = 0;
    s_c_score = 0;
    s_px = (PONG_ARENA_W - PONG_PAD_W) * 0.5f;
    s_cx = (PONG_ARENA_W - PONG_CPU_W) * 0.5f;
    pong_serve_ball(-1);

    watch_create_header(s_root, LV_SYMBOL_LEFT " Games", on_game_back,
                        "Pong", "0 - 0", &s_pong_lbl_score);

    s_pong_arena = lv_obj_create(s_root);
    lv_obj_set_size(s_pong_arena, PONG_ARENA_W, PONG_ARENA_H);
    lv_obj_align(s_pong_arena, LV_ALIGN_TOP_MID, 0, 74);
    lv_obj_set_style_bg_color(s_pong_arena, lv_color_hex(0x0B0D12), 0);
    lv_obj_set_style_bg_opa(s_pong_arena, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_pong_arena, 1, 0);
    lv_obj_set_style_border_color(s_pong_arena, lv_color_hex(0x222733), 0);
    lv_obj_set_style_radius(s_pong_arena, 20, 0);
    lv_obj_set_style_pad_all(s_pong_arena, 0, 0);
    lv_obj_remove_flag(s_pong_arena, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_pong_arena, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_pong_arena, on_pong_touch, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s_pong_arena, on_pong_touch, LV_EVENT_PRESSING, NULL);

    /* Center divider line */
    lv_obj_t *mid = lv_obj_create(s_pong_arena);
    lv_obj_set_size(mid, PONG_ARENA_W - 40, 2);
    lv_obj_set_pos(mid, 20, PONG_ARENA_H / 2 - 1);
    lv_obj_set_style_bg_color(mid, lv_color_hex(0x242A36), 0);
    lv_obj_set_style_bg_opa(mid, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(mid, 0, 0);
    lv_obj_remove_flag(mid, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    s_pong_lbl_hi = lv_label_create(s_pong_arena);
    lv_obj_set_style_text_color(s_pong_lbl_hi, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(s_pong_lbl_hi, &lv_font_montserrat_14, 0);
    lv_obj_set_pos(s_pong_lbl_hi, 14, PONG_ARENA_H / 2 - 22);
    pong_update_labels();

    s_pong_pad_c = lv_obj_create(s_pong_arena);
    lv_obj_set_size(s_pong_pad_c, PONG_CPU_W, PONG_PAD_H);
    lv_obj_set_pos(s_pong_pad_c, (int32_t)s_cx, PONG_TOP_Y);
    lv_obj_set_style_bg_color(s_pong_pad_c, lv_color_hex(COL_ORANGE), 0);
    lv_obj_set_style_bg_opa(s_pong_pad_c, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_pong_pad_c, 0, 0);
    lv_obj_set_style_radius(s_pong_pad_c, 6, 0);
    lv_obj_remove_flag(s_pong_pad_c, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    s_pong_pad_p = lv_obj_create(s_pong_arena);
    lv_obj_set_size(s_pong_pad_p, PONG_PAD_W, PONG_PAD_H);
    lv_obj_set_pos(s_pong_pad_p, (int32_t)s_px, PONG_BOT_Y);
    lv_obj_set_style_bg_color(s_pong_pad_p, lv_color_hex(COL_CYAN), 0);
    lv_obj_set_style_bg_opa(s_pong_pad_p, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_pong_pad_p, 0, 0);
    lv_obj_set_style_radius(s_pong_pad_p, 6, 0);
    lv_obj_remove_flag(s_pong_pad_p, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    s_pong_ball = lv_obj_create(s_pong_arena);
    lv_obj_set_size(s_pong_ball, PONG_BALL_SZ, PONG_BALL_SZ);
    lv_obj_set_pos(s_pong_ball, (int32_t)s_bx, (int32_t)s_by);
    lv_obj_set_style_bg_color(s_pong_ball, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_bg_opa(s_pong_ball, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_pong_ball, 0, 0);
    lv_obj_set_style_radius(s_pong_ball, LV_RADIUS_CIRCLE, 0);
    lv_obj_remove_flag(s_pong_ball, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    s_pong_btn_mode = watch_create_pill_btn(
        s_root,
        s_pong_sav.tilt_mode ? "Mode: Tilt" : "Mode: Touch",
        s_pong_sav.tilt_mode ? COL_PURPLE : COL_CARD2,
        152, 48, on_pong_mode_toggle);
    lv_obj_align(s_pong_btn_mode, LV_ALIGN_TOP_MID, -70, 404);
    s_pong_lbl_mode = lv_obj_get_child(s_pong_btn_mode, 0);

    lv_obj_t *btn_rst = watch_create_pill_btn(s_root, "Reset", COL_CARD2, 124, 48, on_pong_reset);
    lv_obj_align(btn_rst, LV_ALIGN_TOP_MID, 82, 404);

    s_pong_timer = lv_timer_create(pong_timer_cb, 33, NULL);
}

/* --------------------------------------------------------------------------
 * GAMES HUB (2x2 large touch cards)
 * -------------------------------------------------------------------------- */
static void on_hub_card_click(lv_event_t *e) {
    game_view_t v = (game_view_t)(intptr_t)lv_event_get_user_data(e);
    switch_view(v);
}

static bool xo_has_active_board(void) {
    if (s_xo_sav.state != 0) return false;
    for (int i = 0; i < 9; i++) {
        if (s_xo_sav.board[i] != 0) return true;
    }
    return false;
}

static void create_hub_card(int x, int y,
                            uint32_t badge_bg, uint32_t accent,
                            const char *icon_txt, const char *title,
                            const char *sub, game_view_t target) {
    lv_obj_t *card = lv_button_create(s_root);
    lv_obj_set_size(card, 170, 170);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_style_bg_color(card, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x232834), 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_set_style_radius(card, 22, 0);
    lv_obj_set_style_pad_all(card, 10, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 8, 0);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(card, on_hub_card_click, LV_EVENT_CLICKED, (void *)(intptr_t)target);

    lv_obj_t *ico = lv_obj_create(card);
    lv_obj_set_size(ico, 56, 56);
    lv_obj_set_style_bg_color(ico, lv_color_hex(badge_bg), 0);
    lv_obj_set_style_bg_opa(ico, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(ico, 0, 0);
    lv_obj_set_style_radius(ico, 18, 0);
    lv_obj_remove_flag(ico, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *li = lv_label_create(ico);
    lv_label_set_text(li, icon_txt);
    lv_obj_set_style_text_color(li, lv_color_hex(accent), 0);
    lv_obj_set_style_text_font(li, &lv_font_montserrat_20, 0);
    lv_obj_center(li);

    lv_obj_t *lt = lv_label_create(card);
    lv_label_set_text(lt, title);
    lv_obj_set_style_text_color(lt, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_font(lt, &lv_font_montserrat_16, 0);

    lv_obj_t *ls = lv_label_create(card);
    lv_label_set_text(ls, sub);
    lv_obj_set_style_text_color(ls, lv_color_hex(COL_SUB), 0);
    lv_obj_set_style_text_font(ls, &lv_font_montserrat_14, 0);
}

static void build_hub_view(void) {
    watch_create_header(s_root, LV_SYMBOL_LEFT " Apps", on_hub_back,
                        "Games", hw_sd_is_mounted() ? "SD" : "RAM", NULL);

    char sub_pz[24], sub_dn[24], sub_xo[24], sub_pg[24];
    snprintf(sub_pz, sizeof(sub_pz), "Lv.%d  Clr:%u",
             (int)s_pz_sav.level + 1, (unsigned)s_pz_sav.cleared);
    snprintf(sub_dn, sizeof(sub_dn), "Best: %lu", (unsigned long)s_dino_sav.high_score);
    if (xo_has_active_board()) {
        snprintf(sub_xo, sizeof(sub_xo), "Resume OK");
    } else {
        snprintf(sub_xo, sizeof(sub_xo), "W:%u  D:%u",
                 (unsigned)s_xo_sav.wins, (unsigned)s_xo_sav.draws);
    }
    snprintf(sub_pg, sizeof(sub_pg), "Best: %lu", (unsigned long)s_pong_sav.high_score);

    const int left_x = 26;
    const int right_x = 214;
    const int row1_y = 82;
    const int row2_y = 266;

    create_hub_card(left_x,  row1_y, 0x132A38, COL_CYAN,   LV_SYMBOL_SHUFFLE, "Puzzle Box", sub_pz, VIEW_PUZZLE);
    create_hub_card(right_x, row1_y, 0x153322, COL_GREEN,  LV_SYMBOL_PLAY,    "Dino Run",   sub_dn, VIEW_DINO);
    create_hub_card(left_x,  row2_y, 0x331E18, COL_ORANGE, "XO",              "XO vs AI",   sub_xo, VIEW_XO);
    create_hub_card(right_x, row2_y, 0x261C3D, COL_PURPLE, "II",              "Pong",       sub_pg, VIEW_PONG);
}

/* --------------------------------------------------------------------------
 * View Switching, Timer Cleanup & Public Lifecycle
 * -------------------------------------------------------------------------- */
static void stop_all_timers(void) {
    if (s_dino_timer) {
        lv_timer_delete(s_dino_timer);
        s_dino_timer = NULL;
    }
    if (s_xo_ai_timer) {
        lv_timer_delete(s_xo_ai_timer);
        s_xo_ai_timer = NULL;
    }
    if (s_pong_timer) {
        lv_timer_delete(s_pong_timer);
        s_pong_timer = NULL;
    }
    s_dino_running = false;
}

static void save_active_game(void) {
    switch (s_view) {
    case VIEW_PUZZLE: save_puzzle(); break;
    case VIEW_DINO:   save_dino();   break;
    case VIEW_XO:     save_xo();     break;
    case VIEW_PONG:   save_pong();   break;
    case VIEW_HUB:
    default:
        break;
    }
}

static void clear_widget_ptrs(void) {
    s_pz_board = NULL;
    s_pz_lbl_stat = NULL;
    memset(s_pz_cells, 0, sizeof(s_pz_cells));
    memset(s_pz_dots, 0, sizeof(s_pz_dots));
    memset(s_pz_bar_h, 0, sizeof(s_pz_bar_h));
    memset(s_pz_bar_v, 0, sizeof(s_pz_bar_v));

    s_dino_arena = NULL;
    s_dino_char = NULL;
    memset(s_dino_obs, 0, sizeof(s_dino_obs));
    s_dino_lbl_score = NULL;
    s_dino_lbl_hi = NULL;
    s_dino_lbl_hint = NULL;

    memset(s_xo_btns, 0, sizeof(s_xo_btns));
    memset(s_xo_lbls, 0, sizeof(s_xo_lbls));
    s_xo_lbl_stat = NULL;
    s_xo_lbl_turn = NULL;

    s_pong_arena = NULL;
    s_pong_pad_p = NULL;
    s_pong_pad_c = NULL;
    s_pong_ball = NULL;
    s_pong_lbl_score = NULL;
    s_pong_lbl_hi = NULL;
    s_pong_btn_mode = NULL;
    s_pong_lbl_mode = NULL;
}

static void switch_view(game_view_t v) {
    if (!s_root) return;
    save_active_game();
    stop_all_timers();
    lv_obj_clean(s_root);
    clear_widget_ptrs();

    s_view = v;
    switch (v) {
    case VIEW_PUZZLE: build_puzzle_view(); break;
    case VIEW_DINO:   build_dino_view();   break;
    case VIEW_XO:     build_xo_view();     break;
    case VIEW_PONG:   build_pong_view();   break;
    case VIEW_HUB:
    default:          build_hub_view();    break;
    }
}

void scr_games_create(lv_obj_t *scr) {
    s_root = scr;
    watch_style_screen(scr);
    load_all_saves();
    s_view = VIEW_HUB;
    clear_widget_ptrs();
    build_hub_view();
}

void scr_games_on_pause(void) {
    save_active_game();
}

void scr_games_destroy(void) {
    save_active_game();
    stop_all_timers();
    clear_widget_ptrs();
    s_root = NULL;
}
