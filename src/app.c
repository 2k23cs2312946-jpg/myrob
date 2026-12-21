#include "app.h"
#include "sfx.h"
#include <math.h>
#include <string.h>

/* Legend:
 *  ' ' = void, '.' = floor, '#' = wall
 *  'P' = player on floor
 *  '^' = spike, 'G' = goal, 'X' = spike + goal
 *  'o' = pressure plate, 'D' = door
 *  '>','<','U','V' = conveyor belts R/L/U/D
 *  'B' = pushable box on floor
 */
static const LevelDef k_levels[PATCH_MAX_LEVELS] = {
    {
        .name = "ORDER",
        .hint = "PUT GOAL ABOVE SPIKE",
        .par  = 2u,
        .w = 5u, .h = 3u,
        .rows = {
            "#####",
            "#P.X#",
            "#####",
        },
        .num_rules = 3u,
        .rules = { RULE_MOVE, RULE_SPIKE, RULE_GOAL },
    },
    {
        .name = "TWICE",
        .hint = "PUT TWICE ABOVE MOVE",
        .par  = 2u,
        .w = 7u, .h = 3u,
        .rows = {
            "#######",
            "#P^.^G#",
            "#######",
        },
        .num_rules = 4u,
        .rules = { RULE_MOVE, RULE_SPIKE, RULE_GOAL, RULE_TWICE },
    },
    {
        .name = "SKIP",
        .hint = "PUT SKIP ABOVE SPIKE",
        .par  = 4u,
        .w = 7u, .h = 5u,
        .rows = {
            "#######",
            "#..#..#",
            "#P^^^G#",
            "#..#..#",
            "#######",
        },
        .num_rules = 4u,
        .rules = { RULE_SKIP, RULE_GOAL, RULE_MOVE, RULE_SPIKE },
    },
    {
        .name = "CACHE",
        .hint = "PUT CACHE ABOVE DOOR",
        .par  = 4u,
        .w = 7u, .h = 5u,
        .rows = {
            "#######",
            "#...#.#",
            "#Po.DG#",
            "#...#.#",
            "#######",
        },
        .num_rules = 4u,
        .rules = { RULE_MOVE, RULE_DOOR, RULE_CACHE, RULE_GOAL },
    },
    {
        .name = "COURIER",
        .hint = "RUN BELT FOR THE BOX, SKIP THE SPIKE",
        .par  = 9u,
        .w = 8u, .h = 5u,
        .rows = {
            "########",
            "#PB>>o##",
            "#.######",
            "#...D^G#",
            "########",
        },
        .num_rules = 6u,
        .rules = { RULE_SKIP, RULE_BELT, RULE_MOVE, RULE_DOOR, RULE_SPIKE, RULE_GOAL },
    },
    {
        .name = "LEAP",
        .hint = "CACHE DOOR FIRST, THEN TWICE MOVE",
        .par  = 4u,
        .w = 8u, .h = 5u,
        .rows = {
            "########",
            "####.###",
            "#oP^.DG#",
            "####.###",
            "########",
        },
        .num_rules = 6u,
        .rules = { RULE_MOVE, RULE_DOOR, RULE_SPIKE, RULE_GOAL, RULE_CACHE, RULE_TWICE },
    },
    {
        .name = "BRIDGE",
        .hint = "TWICE MOVE, BELT ON, GOAL > SPIKE",
        .par  = 3u,
        .w = 9u, .h = 5u,
        .rows = {
            "#########",
            "####.####",
            "#P^.^>.X#",
            "####.####",
            "#########",
        },
        .num_rules = 5u,
        .rules = { RULE_MOVE, RULE_BELT, RULE_SPIKE, RULE_GOAL, RULE_TWICE },
    },
    {
        .name = "KERNEL",
        .hint = "CACHE DOOR, BELT > MOVE, GOAL > SPIKE",
        .par  = 6u,
        .w = 9u, .h = 5u,
        .rows = {
            "#########",
            "####.####",
            "#oP>^.DX#",
            "####.####",
            "#########",
        },
        .num_rules = 6u,
        .rules = { RULE_MOVE, RULE_BELT, RULE_DOOR, RULE_SPIKE, RULE_GOAL, RULE_CACHE },
    },
    {
        .name = "CORNER",
        .hint = "TURN BOX ON TWO BELTS, SKIP SPIKE",
        .par  = 9u,
        .w = 8u, .h = 5u,
        .rows = {
            "########",
            "#PB>V###",
            "#.##o###",
            "#...^DG#",
            "########",
        },
        .num_rules = 6u,
        .rules = { RULE_SKIP, RULE_BELT, RULE_MOVE, RULE_DOOR, RULE_SPIKE, RULE_GOAL },
    },
    {
        .name = "REBOOT",
        .hint = "CACHE, BELT > MOVE, THEN TWICE, GOAL > SPIKE",
        .par  = 6u,
        .w = 10u, .h = 5u,
        .rows = {
            "##########",
            "#####.####",
            "#oP>^.^DX#",
            "#####.####",
            "##########",
        },
        .num_rules = 7u,
        .rules = { RULE_MOVE, RULE_BELT, RULE_DOOR, RULE_SPIKE, RULE_GOAL, RULE_CACHE, RULE_TWICE },
    },
};

static const char *const k_rule_labels[8] = {
    "MOVE", "SPIKE", "GOAL", "DOOR", "BELT", "SKIP", "CACHE", "TWICE",
};

static const char *const k_rule_descs[8] = {
    "STEP 1 TILE",
    "HAZARD CHECK",
    "WIN CHECK",
    "PLATE GATE",
    "CONVEYOR",
    "OMIT NEXT",
    "LATCH NEXT",
    "RUN NEXT X2",
};

static float randf(AppState *app) {
    uint32_t x = app->rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    app->rng_state = x ? x : 0x9e3779b9u;
    return (float)(x & 0x00FFFFFFu) / (float)0x01000000u;
}

static bool point_in_rect(float px, float py, Rect r) {
    return px >= r.x && px <= r.x + r.w && py >= r.y && py <= r.y + r.h;
}

const LevelDef *app_level_def(uint8_t level_idx) {
    if (level_idx >= PATCH_MAX_LEVELS) level_idx = 0u;
    return &k_levels[level_idx];
}

const char *app_rule_label(RuleKind kind) {
    return (uint32_t)kind < 8u ? k_rule_labels[kind] : "?";
}

const char *app_rule_desc(RuleKind kind) {
    return (uint32_t)kind < 8u ? k_rule_descs[kind] : "";
}

bool app_rule_is_modifier(RuleKind kind) {
    return kind == RULE_SKIP || kind == RULE_CACHE || kind == RULE_TWICE;
}

uint8_t app_count_cleared(const AppState *app) {
    uint8_t n = 0u;
    for (uint8_t i = 0u; i < PATCH_MAX_LEVELS; ++i) {
        if (app->cleared_mask & (1u << i)) n++;
    }
    return n;
}

uint8_t app_count_stars(const AppState *app) {
    uint8_t n = 0u;
    for (uint8_t i = 0u; i < PATCH_MAX_LEVELS; ++i) {
        if (app->star_mask & (1u << i)) n++;
    }
    return n;
}

bool app_all_cleared(const AppState *app) {
    return app_count_cleared(app) == PATCH_MAX_LEVELS;
}

static uint8_t tile_at(const AppState *app, int x, int y) {
    if (x < 0 || y < 0 || x >= (int)app->w || y >= (int)app->h) return TILE_WALL;
    return app->tiles[y * app->w + x];
}

static int box_at(const AppState *app, int x, int y) {
    for (uint8_t i = 0u; i < app->num_boxes; ++i) {
        if (app->box_x[i] == x && app->box_y[i] == y) return (int)i;
    }
    return -1;
}

static bool is_solid(const AppState *app, int x, int y) {
    uint8_t t = tile_at(app, x, y);
    if (t == TILE_VOID || t == TILE_WALL) return true;
    if (t == TILE_DOOR && !app->door_open) return true;
    return false;
}

static void spawn_burst(AppState *app, float x, float y, uint32_t count,
                        float r, float g, float b, float speed, float life, float sz) {
    for (uint32_t i = 0u; i < count; ++i) {
        if (app->particle_count >= PATCH_MAX_PARTICLES) break;
        float ang = randf(app) * 6.2831853f;
        float spd = speed * (0.35f + 0.85f * randf(app));
        Particle *pt = &app->particles[app->particle_count++];
        pt->x = x;
        pt->y = y;
        pt->vx = cosf(ang) * spd;
        pt->vy = sinf(ang) * spd - speed * 0.28f;
        pt->life = life * (0.6f + 0.6f * randf(app));
        pt->max_life = pt->life;
        pt->size = sz * (0.6f + 0.65f * randf(app));
        pt->r = r;
        pt->g = g;
        pt->b = b;
    }
}

static void entity_screen_center(const AppState *app, float gx, float gy, float *ox, float *oy) {
    Layout lay = app_compute_layout(app, app->last_w, app->last_h);
    *ox = lay.board_inner.x + (gx + 0.5f) * lay.tile_sz;
    *oy = lay.board_inner.y + (gy + 0.5f) * lay.tile_sz;
}

static void push_undo(AppState *app) {
    if (app->undo_len >= PATCH_MAX_UNDO) {
        memmove(&app->undo[0], &app->undo[1], (PATCH_MAX_UNDO - 1u) * sizeof(UndoEntry));
        app->undo_len = PATCH_MAX_UNDO - 1u;
    }
    UndoEntry *u = &app->undo[app->undo_len++];
    u->px = app->px;
    u->py = app->py;
    u->dir_x = app->face_x;
    u->dir_y = app->face_y;
    u->num_boxes = app->num_boxes;
    for (uint8_t i = 0u; i < app->num_boxes; ++i) {
        u->box_x[i] = app->box_x[i];
        u->box_y[i] = app->box_y[i];
    }
    u->num_rules = app->num_rules;
    memcpy(u->rules, app->rules, PATCH_MAX_RULES);
    u->door_open = app->door_open ? 1u : 0u;
    u->door_latched = app->door_latched ? 1u : 0u;
    u->status = app->status;
    u->turns = app->turns;
}

void app_init(AppState *app, uint32_t seed) {
    memset(app, 0, sizeof(*app));
    app->rng_state = seed ? seed : 0x51A7C321u;
    app->last_w = 1280.0f;
    app->last_h = 720.0f;
    app->selected_rule = -1;
    app->hover_rule = -1;
    app->drag_rule = -1;
    app->show_hint = true;
    app_load_level(app, 0u);
}

void app_load_level(AppState *app, uint8_t level_idx) {
    if (level_idx >= PATCH_MAX_LEVELS) level_idx = 0u;
    const LevelDef *lv = &k_levels[level_idx];

    app->level_idx = level_idx;
    app->w = lv->w;
    app->h = lv->h;
    app->num_boxes = 0u;
    app->px = 0;
    app->py = 0;
    app->face_x = 1;
    app->face_y = 0;
    memset(app->tiles, TILE_VOID, sizeof(app->tiles));

    for (uint8_t y = 0u; y < lv->h; ++y) {
        const char *row = lv->rows[y];
        for (uint8_t x = 0u; x < lv->w; ++x) {
            char c = row[x];
            uint8_t t = TILE_FLOOR;
            switch (c) {
                case ' ': t = TILE_VOID; break;
                case '.': t = TILE_FLOOR; break;
                case '#': t = TILE_WALL; break;
                case '^': t = TILE_SPIKE; break;
                case 'G': t = TILE_GOAL; break;
                case 'X': t = TILE_SPIKE_GOAL; break;
                case 'o': t = TILE_PLATE; break;
                case 'D': t = TILE_DOOR; break;
                case '>': t = TILE_BELT_R; break;
                case '<': t = TILE_BELT_L; break;
                case 'U': t = TILE_BELT_U; break;
                case 'V': t = TILE_BELT_D; break;
                case 'P':
                    t = TILE_FLOOR;
                    app->px = (int8_t)x;
                    app->py = (int8_t)y;
                    break;
                case 'B':
                    t = TILE_FLOOR;
                    if (app->num_boxes < PATCH_MAX_BOXES) {
                        app->box_x[app->num_boxes] = (int8_t)x;
                        app->box_y[app->num_boxes] = (int8_t)y;
                        app->num_boxes++;
                    }
                    break;
                default: t = TILE_FLOOR; break;
            }
            app->tiles[y * lv->w + x] = t;
        }
    }

    app->num_rules = lv->num_rules;
    memset(app->rules, 0, sizeof(app->rules));
    memset(app->trace, TRACE_NONE, sizeof(app->trace));
    memset(app->rule_swap_flash, 0, sizeof(app->rule_swap_flash));
    for (uint8_t i = 0u; i < lv->num_rules; ++i) {
        app->rules[i] = lv->rules[i];
        app->rule_vis_y[i] = (float)i;
    }

    app->door_open = false;
    app->door_latched = false;
    app->status = STATUS_PLAYING;
    app->turns = 0u;
    app->undo_len = 0u;
    app->trace_timer = 0.0f;
    app->trace_seq_count = 0u;
    app->selected_rule = -1;
    app->drag_rule = -1;
    app->dragging = false;

    app->vis_px = (float)app->px;
    app->vis_py = (float)app->py;
    for (uint8_t i = 0u; i < app->num_boxes; ++i) {
        app->vis_bx[i] = (float)app->box_x[i];
        app->vis_by[i] = (float)app->box_y[i];
    }
    app->hop_t = 0.0f;
    app->bump_t = 0.0f;
    app->shake_t = 0.0f;
    app->status_t = 0.0f;
    app->particle_count = 0u;
}

void app_reset_level(AppState *app) {
    uint8_t idx = app->level_idx;
    app_load_level(app, idx);
    app->sfx_pending |= (1u << SFX_RESET);
}

void app_next_level(AppState *app) {
    uint8_t next = (uint8_t)((app->level_idx + 1u) % PATCH_MAX_LEVELS);
    app_load_level(app, next);
}

bool app_undo(AppState *app) {
    if (app->undo_len == 0u) return false;
    UndoEntry *u = &app->undo[--app->undo_len];
    app->px = u->px;
    app->py = u->py;
    app->face_x = u->dir_x;
    app->face_y = u->dir_y;
    app->num_boxes = u->num_boxes;
    for (uint8_t i = 0u; i < u->num_boxes; ++i) {
        app->box_x[i] = u->box_x[i];
        app->box_y[i] = u->box_y[i];
    }
    app->num_rules = u->num_rules;
    memcpy(app->rules, u->rules, PATCH_MAX_RULES);
    app->door_open = u->door_open != 0u;
    app->door_latched = u->door_latched != 0u;
    app->status = u->status;
    app->turns = u->turns;
    memset(app->trace, TRACE_NONE, sizeof(app->trace));
    app->trace_timer = 0.0f;
    app->status_t = 0.0f;
    app->selected_rule = -1;
    app->drag_rule = -1;
    app->dragging = false;
    app->sfx_pending |= (1u << SFX_UNDO);
    return true;
}

bool app_swap_rules(AppState *app, uint8_t a, uint8_t b) {
    if (a >= app->num_rules || b >= app->num_rules || a == b) return false;
    push_undo(app);
    uint8_t tmp = app->rules[a];
    app->rules[a] = app->rules[b];
    app->rules[b] = tmp;

    float vy = app->rule_vis_y[a];
    app->rule_vis_y[a] = app->rule_vis_y[b];
    app->rule_vis_y[b] = vy;

    app->rule_swap_flash[a] = 1.0f;
    app->rule_swap_flash[b] = 1.0f;
    memset(app->trace, TRACE_NONE, sizeof(app->trace));
    app->trace_timer = 0.0f;
    app->sfx_pending |= (1u << SFX_SWAP);
    return true;
}

bool app_move_rule(AppState *app, uint8_t from, uint8_t to) {
    if (from >= app->num_rules || to >= app->num_rules || from == to) return false;
    push_undo(app);
    uint8_t saved = app->rules[from];
    float saved_y = app->rule_vis_y[from];
    if (from < to) {
        for (uint8_t i = from; i < to; ++i) {
            app->rules[i] = app->rules[i + 1u];
            app->rule_vis_y[i] = app->rule_vis_y[i + 1u];
        }
    } else {
        for (uint8_t i = from; i > to; --i) {
            app->rules[i] = app->rules[i - 1u];
            app->rule_vis_y[i] = app->rule_vis_y[i - 1u];
        }
    }
    app->rules[to] = saved;
    app->rule_vis_y[to] = saved_y;
    app->rule_swap_flash[to] = 1.0f;
    memset(app->trace, TRACE_NONE, sizeof(app->trace));
    app->trace_timer = 0.0f;
    app->sfx_pending |= (1u << SFX_SWAP);
    return true;
}

bool app_move_selected(AppState *app, int dir) {
    if (app->selected_rule < 0 || app->selected_rule >= (int8_t)app->num_rules) return false;
    int target = (int)app->selected_rule + dir;
    if (target < 0 || target >= (int)app->num_rules) return false;
    bool ok = app_move_rule(app, (uint8_t)app->selected_rule, (uint8_t)target);
    if (ok) app->selected_rule = (int8_t)target;
    return ok;
}

static bool try_move_player(AppState *app, int8_t dx, int8_t dy) {
    int nx = app->px + dx;
    int ny = app->py + dy;
    if (is_solid(app, nx, ny)) {
        app->bump_t = 1.0f;
        app->bump_dx = (float)dx;
        app->bump_dy = (float)dy;
        return false;
    }
    int bi = box_at(app, nx, ny);
    if (bi >= 0) {
        int bx = nx + dx;
        int by = ny + dy;
        if (is_solid(app, bx, by) || box_at(app, bx, by) >= 0) {
            app->bump_t = 1.0f;
            app->bump_dx = (float)dx;
            app->bump_dy = (float)dy;
            return false;
        }
        app->box_x[bi] = (int8_t)bx;
        app->box_y[bi] = (int8_t)by;
        app->sfx_pending |= (1u << SFX_BOX);
        float sx, sy;
        entity_screen_center(app, (float)bx, (float)by, &sx, &sy);
        spawn_burst(app, sx, sy + 14.0f, 5u, 0.88f, 0.62f, 0.24f, 60.0f, 0.30f, 4.5f);
    }
    app->px = (int8_t)nx;
    app->py = (int8_t)ny;
    return true;
}

static void apply_belt(AppState *app) {
    uint8_t t = tile_at(app, app->px, app->py);
    int8_t bdx = 0, bdy = 0;
    if (t == TILE_BELT_R) bdx = 1;
    else if (t == TILE_BELT_L) bdx = -1;
    else if (t == TILE_BELT_U) bdy = -1;
    else if (t == TILE_BELT_D) bdy = 1;
    if (bdx || bdy) {
        int nx = app->px + bdx;
        int ny = app->py + bdy;
        if (!is_solid(app, nx, ny) && box_at(app, nx, ny) < 0) {
            app->px = (int8_t)nx;
            app->py = (int8_t)ny;
        }
    }
    for (uint8_t i = 0u; i < app->num_boxes; ++i) {
        uint8_t bt = tile_at(app, app->box_x[i], app->box_y[i]);
        int8_t x = 0, y = 0;
        if (bt == TILE_BELT_R) x = 1;
        else if (bt == TILE_BELT_L) x = -1;
        else if (bt == TILE_BELT_U) y = -1;
        else if (bt == TILE_BELT_D) y = 1;
        if (x || y) {
            int nx = app->box_x[i] + x;
            int ny = app->box_y[i] + y;
            if (!is_solid(app, nx, ny) && box_at(app, nx, ny) < 0 && !(app->px == nx && app->py == ny)) {
                app->box_x[i] = (int8_t)nx;
                app->box_y[i] = (int8_t)ny;
            }
        }
    }
}

static bool any_plate_pressed(const AppState *app) {
    if (tile_at(app, app->px, app->py) == TILE_PLATE) return true;
    for (uint8_t i = 0u; i < app->num_boxes; ++i) {
        if (tile_at(app, app->box_x[i], app->box_y[i]) == TILE_PLATE) return true;
    }
    return false;
}

void app_turn(AppState *app, int8_t dx, int8_t dy) {
    if (app->status != STATUS_PLAYING) return;
    if (dx == 0 && dy == 0) return;

    push_undo(app);
    app->face_x = dx;
    app->face_y = dy;
    app->turns += 1u;

    int8_t prev_px = app->px, prev_py = app->py;
    bool prev_door = app->door_open;

    memset(app->trace, TRACE_NONE, sizeof(app->trace));
    app->trace_seq_count = app->num_rules;
    app->trace_timer = 0.72f;

    bool skip_next = false;
    bool cache_next = false;
    bool twice_next = false;
    bool moved = false;
    bool did_twice_move = false;

    for (uint8_t i = 0u; i < app->num_rules; ++i) {
        RuleKind rk = (RuleKind)app->rules[i];

        if (skip_next) {
            app->trace[i] = TRACE_SKIP;
            skip_next = false;
            cache_next = false;
            twice_next = false;
            continue;
        }
        if (rk == RULE_SKIP) {
            app->trace[i] = TRACE_MOD;
            skip_next = true;
            cache_next = false;
            twice_next = false;
            continue;
        }
        if (rk == RULE_CACHE) {
            app->trace[i] = TRACE_MOD;
            cache_next = true;
            twice_next = false;
            continue;
        }
        if (rk == RULE_TWICE) {
            app->trace[i] = TRACE_MOD;
            twice_next = true;
            cache_next = false;
            continue;
        }

        int reps = twice_next ? 2 : 1;
        bool did_cache = cache_next;
        twice_next = false;
        cache_next = false;

        app->trace[i] = reps == 2 ? TRACE_TWICE : TRACE_RAN;

        for (int rep = 0; rep < reps; ++rep) {
            switch (rk) {
                case RULE_MOVE:
                    if (try_move_player(app, dx, dy)) {
                        moved = true;
                        if (reps == 2) did_twice_move = true;
                    }
                    break;
                case RULE_BELT:
                    apply_belt(app);
                    break;
                case RULE_DOOR: {
                    bool pressed = any_plate_pressed(app);
                    if (did_cache) {
                        app->door_open = app->door_open || pressed;
                        if (app->door_open) app->door_latched = true;
                        app->trace[i] = TRACE_CACHE;
                    } else {
                        app->door_open = pressed;
                        app->door_latched = false;
                    }
                    break;
                }
                case RULE_SPIKE: {
                    uint8_t t = tile_at(app, app->px, app->py);
                    if (t == TILE_SPIKE || t == TILE_SPIKE_GOAL) {
                        app->status = STATUS_DEAD;
                        app->status_t = 0.0f;
                        app->shake_t = 1.0f;
                        app->trace[i] = TRACE_KILL;
                    }
                    break;
                }
                case RULE_GOAL: {
                    uint8_t t = tile_at(app, app->px, app->py);
                    if (t == TILE_GOAL || t == TILE_SPIKE_GOAL) {
                        app->status = STATUS_WON;
                        app->status_t = 0.0f;
                        app->cleared_mask |= (uint16_t)(1u << app->level_idx);
                        uint16_t prev_best = app->best_turns[app->level_idx];
                        if (prev_best == 0u || app->turns < prev_best) {
                            app->best_turns[app->level_idx] = app->turns;
                        }
                        if (app->turns <= k_levels[app->level_idx].par) {
                            app->star_mask |= (uint16_t)(1u << app->level_idx);
                        }
                        app->trace[i] = TRACE_WIN;
                    }
                    break;
                }
                default:
                    break;
            }
            if (app->status != STATUS_PLAYING) break;
        }
        if (app->status != STATUS_PLAYING) break;
    }

    float sx, sy;
    entity_screen_center(app, (float)app->px, (float)app->py, &sx, &sy);
    if (moved || app->px != prev_px || app->py != prev_py) {
        app->hop_t = 1.0f;
        app->sfx_pending |= (1u << (did_twice_move ? SFX_DOUBLE : SFX_STEP));
        float ox, oy;
        entity_screen_center(app, (float)prev_px, (float)prev_py, &ox, &oy);
        spawn_burst(app, ox, oy + 12.0f, 6u, 0.85f, 0.78f, 0.66f, 65.0f, 0.35f, 5.0f);
    } else if (app->bump_t > 0.0f) {
        app->sfx_pending |= (1u << SFX_BUMP);
    }
    if (app->door_open && !prev_door) {
        app->sfx_pending |= (1u << SFX_LATCH);
        for (uint8_t y = 0u; y < app->h; ++y) {
            for (uint8_t x = 0u; x < app->w; ++x) {
                if (app->tiles[y * app->w + x] == TILE_DOOR) {
                    float dcx, dcy;
                    entity_screen_center(app, (float)x, (float)y, &dcx, &dcy);
                    spawn_burst(app, dcx, dcy, 14u, 0.96f, 0.72f, 0.25f, 130.0f, 0.55f, 5.5f);
                }
            }
        }
    }
    if (app->status == STATUS_DEAD) {
        app->sfx_pending |= (1u << SFX_DEAD);
        spawn_burst(app, sx, sy, 28u, 0.88f, 0.24f, 0.29f, 240.0f, 0.65f, 7.0f);
    } else if (app->status == STATUS_WON) {
        app->sfx_pending |= (1u << SFX_WIN);
        spawn_burst(app, sx, sy, 24u, 0.19f, 0.74f, 0.48f, 290.0f, 1.0f, 8.0f);
        spawn_burst(app, sx, sy, 18u, 0.96f, 0.75f, 0.26f, 240.0f, 0.90f, 7.0f);
        spawn_burst(app, sx, sy, 14u, 0.94f, 0.38f, 0.30f, 210.0f, 0.85f, 6.0f);
    }
}

void app_step(AppState *app, float dt) {
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.05f) dt = 0.05f;
    app->frame += 1u;
    app->elapsed_s += dt;

    float lerp = 1.0f - expf(-22.0f * dt);
    app->vis_px += ((float)app->px - app->vis_px) * lerp;
    app->vis_py += ((float)app->py - app->vis_py) * lerp;
    for (uint8_t i = 0u; i < app->num_boxes; ++i) {
        app->vis_bx[i] += ((float)app->box_x[i] - app->vis_bx[i]) * lerp;
        app->vis_by[i] += ((float)app->box_y[i] - app->vis_by[i]) * lerp;
    }

    float rule_lerp = 1.0f - expf(-20.0f * dt);
    for (uint8_t i = 0u; i < app->num_rules; ++i) {
        app->rule_vis_y[i] += ((float)i - app->rule_vis_y[i]) * rule_lerp;
        if (app->rule_swap_flash[i] > 0.0f) {
            app->rule_swap_flash[i] -= dt * 4.5f;
            if (app->rule_swap_flash[i] < 0.0f) app->rule_swap_flash[i] = 0.0f;
        }
    }

    if (app->hop_t > 0.0f)       { app->hop_t -= dt * 7.5f; if (app->hop_t < 0.0f) app->hop_t = 0.0f; }
    if (app->bump_t > 0.0f)      { app->bump_t -= dt * 8.0f; if (app->bump_t < 0.0f) app->bump_t = 0.0f; }
    if (app->shake_t > 0.0f)     { app->shake_t -= dt * 3.8f; if (app->shake_t < 0.0f) app->shake_t = 0.0f; }
    if (app->trace_timer > 0.0f) { app->trace_timer -= dt; if (app->trace_timer < 0.0f) app->trace_timer = 0.0f; }
    if (app->status != STATUS_PLAYING) app->status_t += dt;

    uint32_t write = 0u;
    for (uint32_t i = 0u; i < app->particle_count; ++i) {
        Particle pt = app->particles[i];
        pt.life -= dt;
        if (pt.life <= 0.0f) continue;
        pt.x += pt.vx * dt;
        pt.y += pt.vy * dt;
        pt.vy += 320.0f * dt;
        pt.vx *= (1.0f - 2.2f * dt);
        app->particles[write++] = pt;
    }
    app->particle_count = write;
}

Layout app_compute_layout(const AppState *app, float win_w, float win_h) {
    Layout l;
    memset(&l, 0, sizeof(l));
    if (win_w < 320.0f) win_w = 320.0f;
    if (win_h < 240.0f) win_h = 240.0f;
    l.win_w = win_w;
    l.win_h = win_h;

    float pad = fminf(win_w, win_h) * 0.042f;
    float header_h = 68.0f;
    float footer_h = 44.0f;
    float panel_w = fminf(392.0f, fmaxf(286.0f, win_w * 0.308f));

    l.panel_box.x = win_w - pad - panel_w;
    l.panel_box.y = header_h + pad * 0.35f;
    l.panel_box.w = panel_w;
    l.panel_box.h = win_h - header_h - footer_h - pad * 0.7f;

    float p_pad = 22.0f;
    float chip_top = l.panel_box.y + 68.0f;
    float chip_bot = l.panel_box.y + l.panel_box.h - 62.0f;
    float avail_h = fmaxf(120.0f, chip_bot - chip_top);
    uint8_t nr = app->num_rules ? app->num_rules : 1u;
    float gap = 10.0f;
    float chip_h = fminf(68.0f, (avail_h - gap * (float)(nr - 1u)) / (float)nr);
    float total_chips_h = chip_h * (float)nr + gap * (float)(nr - 1u);
    float start_y = chip_top + (avail_h - total_chips_h) * 0.38f;

    for (uint8_t i = 0u; i < nr; ++i) {
        l.rule_rects[i] = (Rect){
            .x = l.panel_box.x + p_pad + 6.0f,
            .y = start_y + (float)i * (chip_h + gap),
            .w = l.panel_box.w - p_pad * 2.0f - 6.0f,
            .h = chip_h,
        };
    }

    float btn_w = (l.panel_box.w - p_pad * 2.0f - 10.0f) * 0.5f;
    float btn_y = l.panel_box.y + l.panel_box.h - 50.0f;
    l.btn_undo  = (Rect){ l.panel_box.x + p_pad, btn_y, btn_w, 34.0f };
    l.btn_reset = (Rect){ l.panel_box.x + p_pad + btn_w + 10.0f, btn_y, btn_w, 34.0f };

    float left_area_x = pad;
    float left_area_w = l.panel_box.x - pad * 1.75f;
    float left_area_y = header_h + pad * 0.35f;
    float left_area_h = win_h - header_h - footer_h - pad * 0.7f;

    float tray_pad = 22.0f;
    float max_tw = (left_area_w - tray_pad * 2.0f) / (float)(app->w ? app->w : 1u);
    float max_th = (left_area_h - 86.0f - tray_pad * 2.0f) / (float)(app->h ? app->h : 1u);
    l.tile_sz = floorf(fminf(86.0f, fmaxf(34.0f, fminf(max_tw, max_th))));

    float inner_w = l.tile_sz * (float)app->w;
    float inner_h = l.tile_sz * (float)app->h;
    l.board_inner = (Rect){
        .x = floorf(left_area_x + (left_area_w - inner_w) * 0.5f),
        .y = floorf(left_area_y + (left_area_h - 60.0f - inner_h) * 0.5f),
        .w = inner_w,
        .h = inner_h,
    };
    l.board_box = (Rect){
        .x = l.board_inner.x - tray_pad,
        .y = l.board_inner.y - tray_pad,
        .w = inner_w + tray_pad * 2.0f,
        .h = inner_h + tray_pad * 2.0f,
    };

    /* Level dots in header center */
    float dot_sz = 26.0f;
    float dot_gap = 7.0f;
    float dots_w = (float)PATCH_MAX_LEVELS * dot_sz + (float)(PATCH_MAX_LEVELS - 1u) * dot_gap;
    float dots_x = (win_w - dots_w) * 0.5f;
    for (uint8_t i = 0u; i < PATCH_MAX_LEVELS; ++i) {
        l.level_dots[i] = (Rect){ dots_x + (float)i * (dot_sz + dot_gap), 21.0f, dot_sz, dot_sz };
    }

    l.btn_next = (Rect){
        .x = l.board_box.x + (l.board_box.w - 230.0f) * 0.5f,
        .y = l.board_box.y + l.board_box.h + 22.0f,
        .w = 230.0f,
        .h = 42.0f,
    };
    l.btn_hint = (Rect){
        .x = l.board_box.x + l.board_box.w - 72.0f,
        .y = l.board_box.y + l.board_box.h + 18.0f,
        .w = 72.0f,
        .h = 26.0f,
    };
    l.btn_mute = (Rect){ win_w - 28.0f - 158.0f - 76.0f, 20.0f, 66.0f, 30.0f };
    return l;
}

void app_pointer_down(AppState *app, float x, float y, float win_w, float win_h) {
    app->last_w = win_w;
    app->last_h = win_h;
    Layout lay = app_compute_layout(app, win_w, win_h);

    for (uint8_t i = 0u; i < PATCH_MAX_LEVELS; ++i) {
        if (point_in_rect(x, y, lay.level_dots[i])) {
            app_load_level(app, i);
            return;
        }
    }
    if (point_in_rect(x, y, lay.btn_undo)) {
        app_undo(app);
        return;
    }
    if (point_in_rect(x, y, lay.btn_reset)) {
        app_reset_level(app);
        return;
    }
    if (app->status == STATUS_WON && point_in_rect(x, y, lay.btn_next)) {
        app_next_level(app);
        return;
    }
    if (app->status == STATUS_PLAYING && point_in_rect(x, y, lay.btn_hint)) {
        app->show_hint = !app->show_hint;
        return;
    }

    for (uint8_t i = 0u; i < app->num_rules; ++i) {
        if (point_in_rect(x, y, lay.rule_rects[i])) {
            app->drag_rule = (int8_t)i;
            app->drag_y = y;
            app->drag_start_y = y;
            app->drag_offset_y = y - lay.rule_rects[i].y;
            app->dragging = false;
            return;
        }
    }
    app->selected_rule = -1;
}

void app_pointer_move(AppState *app, float x, float y, float win_w, float win_h) {
    app->last_w = win_w;
    app->last_h = win_h;
    Layout lay = app_compute_layout(app, win_w, win_h);

    app->hover_rule = -1;
    for (uint8_t i = 0u; i < app->num_rules; ++i) {
        if (point_in_rect(x, y, lay.rule_rects[i])) {
            app->hover_rule = (int8_t)i;
            break;
        }
    }

    app->hover_btn = 0;
    if (point_in_rect(x, y, lay.btn_undo)) app->hover_btn = 1;
    else if (point_in_rect(x, y, lay.btn_reset)) app->hover_btn = 2;
    else if (app->status == STATUS_WON && point_in_rect(x, y, lay.btn_next)) app->hover_btn = 3;
    else if (app->status == STATUS_PLAYING && point_in_rect(x, y, lay.btn_hint)) app->hover_btn = 4;
    else if (point_in_rect(x, y, lay.btn_mute)) app->hover_btn = 5;
    else {
        for (uint8_t i = 0u; i < PATCH_MAX_LEVELS; ++i) {
            if (point_in_rect(x, y, lay.level_dots[i])) {
                app->hover_btn = (int8_t)(10 + i);
                break;
            }
        }
    }

    if (app->drag_rule >= 0) {
        app->drag_y = y;
        if (fabsf(y - app->drag_start_y) > 8.0f) {
            app->dragging = true;
            app->selected_rule = app->drag_rule;
        }
        if (app->dragging && app->num_rules > 1u) {
            float chip_center_y = y - app->drag_offset_y + lay.rule_rects[0].h * 0.5f;
            int8_t target = app->drag_rule;
            float best = 1e9f;
            for (uint8_t i = 0u; i < app->num_rules; ++i) {
                float cy = lay.rule_rects[i].y + lay.rule_rects[i].h * 0.5f;
                float d = fabsf(chip_center_y - cy);
                if (d < best) { best = d; target = (int8_t)i; }
            }
            if (target != app->drag_rule) {
                app_move_rule(app, (uint8_t)app->drag_rule, (uint8_t)target);
                app->drag_rule = target;
                app->selected_rule = target;
            }
        }
    }
}

void app_pointer_up(AppState *app, float x, float y, float win_w, float win_h) {
    app->last_w = win_w;
    app->last_h = win_h;
    (void)x;
    (void)y;
    if (app->drag_rule >= 0) {
        if (!app->dragging) {
            if (app->selected_rule < 0) {
                app->selected_rule = app->drag_rule;
            } else if (app->selected_rule == app->drag_rule) {
                app->selected_rule = -1;
            } else {
                app_swap_rules(app, (uint8_t)app->selected_rule, (uint8_t)app->drag_rule);
                app->selected_rule = -1;
            }
        }
        app->drag_rule = -1;
        app->dragging = false;
    }
}
