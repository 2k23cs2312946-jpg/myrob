#ifndef PATCH_APP_H
#define PATCH_APP_H

#include <stdbool.h>
#include <stdint.h>

#define PATCH_MAX_W          10u
#define PATCH_MAX_H          7u
#define PATCH_MAX_RULES      8u
#define PATCH_MAX_LEVELS     10u
#define PATCH_MAX_UNDO       128u
#define PATCH_MAX_PARTICLES  128u
#define PATCH_MAX_BOXES      4u

typedef enum TileKind {
    TILE_VOID       = 0,
    TILE_FLOOR      = 1,
    TILE_WALL       = 2,
    TILE_SPIKE      = 3,
    TILE_GOAL       = 4,
    TILE_SPIKE_GOAL = 5,
    TILE_PLATE      = 6,
    TILE_DOOR       = 7,
    TILE_BELT_R     = 8,
    TILE_BELT_L     = 9,
    TILE_BELT_U     = 10,
    TILE_BELT_D     = 11,
} TileKind;

typedef enum RuleKind {
    RULE_MOVE  = 0,
    RULE_SPIKE = 1,
    RULE_GOAL  = 2,
    RULE_DOOR  = 3,
    RULE_BELT  = 4,
    RULE_SKIP  = 5, /* skips the next rule */
    RULE_CACHE = 6, /* latches the next DOOR rule's open state */
    RULE_TWICE = 7, /* runs the next rule twice in one turn */
} RuleKind;

typedef enum GameStatus {
    STATUS_PLAYING = 0,
    STATUS_DEAD    = 1,
    STATUS_WON     = 2,
} GameStatus;

typedef enum TraceKind {
    TRACE_NONE  = 0,
    TRACE_RAN   = 1,
    TRACE_SKIP  = 2,
    TRACE_TWICE = 3,
    TRACE_CACHE = 4,
    TRACE_KILL  = 5,
    TRACE_WIN   = 6,
    TRACE_MOD   = 7,
} TraceKind;

typedef struct Rect {
    float x, y, w, h;
} Rect;

typedef struct Layout {
    float win_w, win_h;
    float tile_sz;
    Rect  board_box;
    Rect  board_inner;
    Rect  panel_box;
    Rect  rule_rects[PATCH_MAX_RULES];
    Rect  level_dots[PATCH_MAX_LEVELS];
    Rect  btn_undo;
    Rect  btn_reset;
    Rect  btn_next;
    Rect  btn_hint;
    Rect  btn_mute;
} Layout;

typedef struct Particle {
    float x, y;
    float vx, vy;
    float life;
    float max_life;
    float size;
    float r, g, b;
} Particle;

typedef struct UndoEntry {
    int8_t   px, py;
    int8_t   dir_x, dir_y;
    uint8_t  num_boxes;
    int8_t   box_x[PATCH_MAX_BOXES];
    int8_t   box_y[PATCH_MAX_BOXES];
    uint8_t  num_rules;
    uint8_t  rules[PATCH_MAX_RULES];
    uint8_t  door_open;
    uint8_t  door_latched;
    uint8_t  status;
    uint16_t turns;
} UndoEntry;

typedef struct LevelDef {
    const char *name;
    const char *hint;
    uint8_t     par;
    uint8_t     w, h;
    const char *rows[PATCH_MAX_H];
    uint8_t     num_rules;
    uint8_t     rules[PATCH_MAX_RULES];
} LevelDef;

typedef struct AppState {
    uint32_t   frame;
    uint32_t   rng_state;
    float      elapsed_s;

    uint8_t    level_idx;
    uint16_t   cleared_mask;
    uint16_t   star_mask;
    uint16_t   best_turns[PATCH_MAX_LEVELS];
    uint16_t   cleared_mask_pad;
    bool       show_hint;
    uint32_t   sfx_pending; /* bitmask of SfxId triggered since last drain */

    uint8_t    w, h;
    uint8_t    tiles[PATCH_MAX_H * PATCH_MAX_W];

    int8_t     px, py;
    int8_t     face_x, face_y;
    uint8_t    num_boxes;
    int8_t     box_x[PATCH_MAX_BOXES];
    int8_t     box_y[PATCH_MAX_BOXES];

    uint8_t    num_rules;
    uint8_t    rules[PATCH_MAX_RULES];
    uint8_t    trace[PATCH_MAX_RULES];
    float      trace_timer;
    uint8_t    trace_seq_count;

    bool       door_open;
    bool       door_latched;
    uint8_t    status;
    uint16_t   turns;

    /* Selection / hover / drag state for rule chips */
    int8_t     selected_rule;
    int8_t     hover_rule;
    int8_t     drag_rule;
    int8_t     hover_btn; /* 0 none, 1 undo, 2 reset, 3 next, 4 hint, 5 mute, 10+i dot */
    float      drag_y;
    float      drag_offset_y;
    float      drag_start_y;
    bool       dragging;

    /* Smooth visual animation */
    float      vis_px, vis_py;
    float      vis_bx[PATCH_MAX_BOXES], vis_by[PATCH_MAX_BOXES];
    float      hop_t;
    float      bump_t;
    float      bump_dx, bump_dy;
    float      shake_t;
    float      status_t;
    float      rule_swap_flash[PATCH_MAX_RULES];
    float      rule_vis_y[PATCH_MAX_RULES];

    /* Undo stack */
    uint16_t   undo_len;
    UndoEntry  undo[PATCH_MAX_UNDO];

    /* Particles */
    uint32_t   particle_count;
    Particle   particles[PATCH_MAX_PARTICLES];
    float      last_w, last_h;
} AppState;

void            app_init(AppState *app, uint32_t seed);
void            app_load_level(AppState *app, uint8_t level_idx);
void            app_reset_level(AppState *app);
void            app_next_level(AppState *app);
bool            app_undo(AppState *app);
bool            app_swap_rules(AppState *app, uint8_t a, uint8_t b);
bool            app_move_rule(AppState *app, uint8_t from, uint8_t to);
bool            app_move_selected(AppState *app, int dir);
void            app_turn(AppState *app, int8_t dx, int8_t dy);
void            app_step(AppState *app, float dt);

void            app_pointer_down(AppState *app, float x, float y, float win_w, float win_h);
void            app_pointer_move(AppState *app, float x, float y, float win_w, float win_h);
void            app_pointer_up(AppState *app, float x, float y, float win_w, float win_h);

uint8_t         app_count_cleared(const AppState *app);
uint8_t         app_count_stars(const AppState *app);
bool            app_all_cleared(const AppState *app);

Layout          app_compute_layout(const AppState *app, float win_w, float win_h);
const LevelDef *app_level_def(uint8_t level_idx);
const char     *app_rule_label(RuleKind kind);
const char     *app_rule_desc(RuleKind kind);
bool            app_rule_is_modifier(RuleKind kind);

#endif
