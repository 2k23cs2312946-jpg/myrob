#include "mu/mu_macros.h"
#include "mu/mu_input.h"
#include "mu/mu_time.h"

#include "platform.h"
#include "fg.h"
#include "text.h"
#include "sfx.h"
#include "app.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "external/glfw/deps/stb_image_write.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MAX_INSTANCES 4096u

typedef struct Inst {
    float    rect[4];   /* xy center, zw half-size */
    float    color[4];
    float    color2[4];
    float    params[4]; /* x radius/angle, y border/stroke, z soft/pad, w kind */
    uint32_t glyph[4];
} Inst;

PUSH(PatchPush,
    uint64_t instances;
    float    screen_w;
    float    screen_h;
    float    time;
    uint32_t count;
);

static const float SHAPE_RECT    = 0.0f;
static const float SHAPE_CIRCLE  = 1.0f;
static const float SHAPE_DIAMOND = 2.0f;
static const float SHAPE_CHEVRON = 3.0f;
static const float SHAPE_RING    = 5.0f;
static const float SHAPE_DASH_H  = 6.0f;
static const float SHAPE_SHADOW  = 7.0f;
static const float SHAPE_SPIKE   = 8.0f;

typedef struct DrawList {
    Inst    *dst;
    uint32_t count;
    uint32_t cap;
} DrawList;

typedef struct Col {
    float r, g, b, a;
} Col;

static TextRenderer *g_bold = NULL;
static TextRenderer *g_body = NULL;
static SfxEngine    *g_sfx  = NULL;

static void progress_path(char *out, size_t cap) {
    const char *xdg = getenv("XDG_DATA_HOME");
    const char *home = getenv("HOME");
    if (xdg && xdg[0]) {
        snprintf(out, cap, "%s/patch", xdg);
        mkdir(out, 0755);
        snprintf(out, cap, "%s/patch/progress.txt", xdg);
    } else if (home && home[0]) {
        snprintf(out, cap, "%s/.local/share/patch", home);
        mkdir(out, 0755);
        snprintf(out, cap, "%s/.local/share/patch/progress.txt", home);
    } else {
        out[0] = '\0';
    }
}

static void load_progress(AppState *app) {
    char p[512];
    progress_path(p, sizeof(p));
    if (!p[0]) return;
    FILE *f = fopen(p, "r");
    if (!f) return;
    unsigned cm = 0u, sm = 0u;
    if (fscanf(f, "%u %u", &cm, &sm) == 2) {
        app->cleared_mask = (uint16_t)cm;
        app->star_mask = (uint16_t)sm;
        for (uint8_t i = 0u; i < PATCH_MAX_LEVELS; ++i) {
            unsigned b = 0u;
            if (fscanf(f, "%u", &b) == 1) app->best_turns[i] = (uint16_t)b;
        }
    }
    fclose(f);
}

static void save_progress(const AppState *app) {
    char p[512];
    progress_path(p, sizeof(p));
    if (!p[0]) return;
    FILE *f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "%u %u", (unsigned)app->cleared_mask, (unsigned)app->star_mask);
    for (uint8_t i = 0u; i < PATCH_MAX_LEVELS; ++i) {
        fprintf(f, " %u", (unsigned)app->best_turns[i]);
    }
    fputc('\n', f);
    fclose(f);
}

static Col rgba(uint32_t hex, float a) {
    return (Col){
        ((hex >> 16) & 0xFFu) / 255.0f,
        ((hex >>  8) & 0xFFu) / 255.0f,
        ( hex        & 0xFFu) / 255.0f,
        a,
    };
}

static uint32_t col_rgb(Col c) {
    uint32_t r = (uint32_t)(c.r * 255.0f + 0.5f);
    uint32_t g = (uint32_t)(c.g * 255.0f + 0.5f);
    uint32_t b = (uint32_t)(c.b * 255.0f + 0.5f);
    if (r > 255u) r = 255u;
    if (g > 255u) g = 255u;
    if (b > 255u) b = 255u;
    return (r << 16) | (g << 8) | b;
}

static Col mix_col(Col a, Col b, float t) {
    return (Col){
        a.r + (b.r - a.r) * t,
        a.g + (b.g - a.g) * t,
        a.b + (b.b - a.b) * t,
        a.a + (b.a - a.a) * t,
    };
}

static void emit_inst(DrawList *dl, float cx, float cy, float hw, float hh,
                      Col c, Col c2, float p0, float p1, float p2, float kind) {
    if (dl->count >= dl->cap) return;
    Inst *it = &dl->dst[dl->count++];
    it->rect[0] = cx; it->rect[1] = cy; it->rect[2] = hw; it->rect[3] = hh;
    it->color[0] = c.r; it->color[1] = c.g; it->color[2] = c.b; it->color[3] = c.a;
    it->color2[0] = c2.r; it->color2[1] = c2.g; it->color2[2] = c2.b; it->color2[3] = c2.a;
    it->params[0] = p0; it->params[1] = p1; it->params[2] = p2; it->params[3] = kind;
    it->glyph[0] = 0u; it->glyph[1] = 0u; it->glyph[2] = 0u; it->glyph[3] = 0u;
}

static void emit_rect(DrawList *dl, float x, float y, float w, float h, float r, Col fill) {
    emit_inst(dl, x + w * 0.5f, y + h * 0.5f, w * 0.5f, h * 0.5f, fill, fill, r, 0.0f, 1.5f, SHAPE_RECT);
}

static void emit_rect_b(DrawList *dl, float x, float y, float w, float h, float r, float bw, Col fill, Col border) {
    emit_inst(dl, x + w * 0.5f, y + h * 0.5f, w * 0.5f, h * 0.5f, fill, border, r, bw, 1.5f, SHAPE_RECT);
}

static void emit_shadow(DrawList *dl, float x, float y, float w, float h, float r, float blur, float alpha) {
    emit_inst(dl, x + w * 0.5f, y + h * 0.5f, w * 0.5f, h * 0.5f,
              rgba(0x1E1A16u, alpha), rgba(0x1E1A16u, 0.0f), r, 0.0f, blur, SHAPE_SHADOW);
}

static void emit_circle(DrawList *dl, float cx, float cy, float rx, float ry, Col c) {
    emit_inst(dl, cx, cy, rx, ry, c, c, 0.0f, 0.0f, 0.8f, SHAPE_CIRCLE);
}

static void emit_glow(DrawList *dl, float cx, float cy, float r, Col c) {
    emit_inst(dl, cx, cy, r, r, c, c, 0.0f, 0.0f, r * 0.65f, SHAPE_CIRCLE);
}

static void emit_ring(DrawList *dl, float cx, float cy, float r, float thick, Col c) {
    emit_inst(dl, cx, cy, r, r, c, c, 0.0f, thick, 1.2f, SHAPE_RING);
}

static void emit_diamond(DrawList *dl, float cx, float cy, float hw, float hh, float bw, Col c, Col c2) {
    emit_inst(dl, cx, cy, hw, hh, c, c2, 0.0f, bw, 1.2f, SHAPE_DIAMOND);
}

static void emit_spike(DrawList *dl, float cx, float cy, float r, Col c, Col c2) {
    emit_inst(dl, cx, cy, r, r, c, c2, 0.0f, 0.0f, 1.2f, SHAPE_SPIKE);
}

static void emit_chevron(DrawList *dl, float cx, float cy, float r, float ang, Col c) {
    emit_inst(dl, cx, cy, r, r, c, c, ang, 0.0f, 1.2f, SHAPE_CHEVRON);
}

static void emit_dash_h(DrawList *dl, float x, float y, float w, float h, float period, float phase, Col c) {
    emit_inst(dl, x + w * 0.5f, y + h * 0.5f, w * 0.5f, h * 0.5f, c, c, period, phase, 1.2f, SHAPE_DASH_H);
}

static Col rule_accent(RuleKind rk) {
    switch (rk) {
        case RULE_MOVE:  return rgba(0xE85D4Au, 1.0f);
        case RULE_SPIKE: return rgba(0xD63B4Bu, 1.0f);
        case RULE_GOAL:  return rgba(0x28A971u, 1.0f);
        case RULE_DOOR:  return rgba(0xC98A2Cu, 1.0f);
        case RULE_BELT:  return rgba(0x3E7CB1u, 1.0f);
        case RULE_SKIP:  return rgba(0x6C5B7Bu, 1.0f);
        case RULE_CACHE: return rgba(0xD97706u, 1.0f);
        case RULE_TWICE: return rgba(0x2A9D8Fu, 1.0f);
        default:         return rgba(0x525B6Cu, 1.0f);
    }
}

static void emit_rule_icon(DrawList *dl, RuleKind rk, float cx, float cy, float s, Col c) {
    switch (rk) {
        case RULE_MOVE:
            emit_rect(dl, cx - s * 0.55f, cy - s * 0.14f, s * 0.85f, s * 0.28f, s * 0.1f, c);
            emit_chevron(dl, cx + s * 0.15f, cy, s * 0.62f, 0.0f, c);
            break;
        case RULE_SPIKE:
            emit_spike(dl, cx, cy, s * 0.68f, c, rgba(0xFFE4E6u, 0.7f));
            break;
        case RULE_GOAL:
            emit_diamond(dl, cx, cy, s * 0.62f, s * 0.62f, 0.0f, c, c);
            emit_diamond(dl, cx, cy, s * 0.26f, s * 0.26f, 0.0f, rgba(0xFFFDF8u, 0.92f), c);
            break;
        case RULE_DOOR:
            emit_rect(dl, cx - s * 0.52f, cy - s * 0.55f, s * 1.04f, s * 1.1f, s * 0.16f, c);
            emit_rect(dl, cx - s * 0.36f, cy - s * 0.39f, s * 0.72f, s * 0.78f, s * 0.08f, rgba(0xFFFDF8u, 1.0f));
            emit_rect(dl, cx - s * 0.18f, cy - s * 0.36f, s * 0.12f, s * 0.72f, 1.0f, c);
            emit_rect(dl, cx + s * 0.06f, cy - s * 0.36f, s * 0.12f, s * 0.72f, 1.0f, c);
            break;
        case RULE_BELT:
            emit_chevron(dl, cx - s * 0.22f, cy, s * 0.48f, 0.0f, c);
            emit_chevron(dl, cx + s * 0.24f, cy, s * 0.48f, 0.0f, c);
            break;
        case RULE_SKIP:
            emit_rect(dl, cx - s * 0.44f, cy - s * 0.48f, s * 0.29f, s * 0.96f, 2.0f, c);
            emit_rect(dl, cx + s * 0.15f, cy - s * 0.48f, s * 0.29f, s * 0.96f, 2.0f, c);
            break;
        case RULE_CACHE:
            emit_ring(dl, cx, cy - s * 0.18f, s * 0.36f, 2.6f, c);
            emit_rect(dl, cx - s * 0.45f, cy - s * 0.08f, s * 0.9f, s * 0.62f, 2.5f, c);
            emit_circle(dl, cx, cy + s * 0.22f, s * 0.10f, s * 0.10f, rgba(0xFFFDF8u, 0.95f));
            break;
        case RULE_TWICE:
            text_draw_center(g_bold, cx, cy, s * 0.78f, col_rgb(c), c.a, "2X");
            break;
    }
}

static void build_scene(DrawList *dl, const AppState *app, float w, float h) {
    Layout lay = app_compute_layout(app, w, h);
    const LevelDef *lv = app_level_def(app->level_idx);
    float t = app->elapsed_s;

    float shx = 0.0f, shy = 0.0f;
    if (app->shake_t > 0.0f) {
        float mag = app->shake_t * app->shake_t * 10.0f;
        shx = sinf(t * 72.0f) * mag;
        shy = cosf(t * 59.0f) * mag * 0.7f;
    }

    /* ── Header bar ─────────────────────────────────────────────────────── */
    emit_rect(dl, 28.0f, 19.0f, 10.0f, 30.0f, 4.0f, rgba(0xE85D4Au, 1.0f));
    text_draw(g_bold, 47.0f, 16.0f, 29.0f, 0x2B303Au, 1.0f, "PATCH");
    text_draw(g_body, 152.0f, 27.0f, 12.5f, 0x7A7265u, 0.95f, "EDIT THE TICK LOOP");

    /* Level selector dots + gold par star pips */
    for (uint8_t i = 0u; i < PATCH_MAX_LEVELS; ++i) {
        Rect r = lay.level_dots[i];
        bool active  = (i == app->level_idx);
        bool cleared = (app->cleared_mask & (1u << i)) != 0u;
        bool starred = (app->star_mask & (1u << i)) != 0u;
        bool hov     = (app->hover_btn == (int8_t)(10 + i));

        Col fill = active  ? rgba(0xE85D4Au, 1.0f)
                 : cleared ? rgba(0x28A971u, 1.0f)
                 : hov     ? rgba(0xECE4D6u, 1.0f)
                 : rgba(0xDDD4C3u, 1.0f);
        Col bord = active  ? rgba(0xB83C2Cu, 1.0f)
                 : cleared ? rgba(0x1E8758u, 1.0f)
                 : hov     ? rgba(0x9E9382u, 1.0f)
                 : rgba(0xBFB5A3u, 1.0f);
        if (active) emit_shadow(dl, r.x, r.y + 3.0f, r.w, r.h, 8.0f, 6.0f, 0.24f);
        emit_rect_b(dl, r.x, r.y, r.w, r.h, 8.0f, active ? 2.0f : 1.5f, fill, bord);
        char num[3];
        snprintf(num, sizeof(num), "%u", (unsigned)(i + 1u));
        text_draw_center(g_bold, r.x + r.w * 0.5f, r.y + r.h * 0.5f, (i == 9u) ? 11.5f : 13.0f,
                         (active || cleared) ? 0xFFFDF8u : 0x524D43u, 1.0f, num);
        if (starred) {
            emit_diamond(dl, r.x + r.w * 0.5f, r.y - 5.5f, 4.5f, 4.5f, 0.0f,
                         rgba(0xF59E0Bu, 1.0f), rgba(0xFFF3C4u, 1.0f));
        }
    }

    /* Subtle SFX mute pill */
    {
        bool muted = sfx_is_muted(g_sfx) || !sfx_available(g_sfx);
        bool mhov = (app->hover_btn == 5);
        Rect mr = lay.btn_mute;
        emit_rect_b(dl, mr.x, mr.y, mr.w, mr.h, 15.0f, 1.5f,
                    mhov ? rgba(0xEAE2D3u, 1.0f) : rgba(0xFAF5EAu, 0.96f), rgba(0xD2C8B6u, 1.0f));
        text_draw_center(g_bold, mr.x + mr.w * 0.5f, mr.y + mr.h * 0.5f, 11.0f,
                         muted ? 0x9A9080u : 0x2E3440u, 1.0f, muted ? "SFX OFF" : "SFX ON");
    }

    /* Subtle header completion progress hairline */
    {
        float prog = (float)app_count_cleared(app) / (float)PATCH_MAX_LEVELS;
        emit_rect(dl, 0.0f, 64.0f, w, 2.0f, 0.0f, rgba(0xDDD4C3u, 0.55f));
        if (prog > 0.0f) {
            emit_rect(dl, 0.0f, 64.0f, w * prog, 2.5f, 0.0f, rgba(0x28A971u, 0.92f));
        }
    }

    /* Turn + Par counter pill */
    char turn_buf[32];
    snprintf(turn_buf, sizeof(turn_buf), "TURN %u  /  PAR %u", (unsigned)app->turns, (unsigned)lv->par);
    float tp_w = 158.0f;
    emit_rect_b(dl, w - 28.0f - tp_w, 20.0f, tp_w, 30.0f, 15.0f, 1.5f,
                rgba(0xFAF5EAu, 0.96f), rgba(0xD2C8B6u, 1.0f));
    text_draw_center(g_bold, w - 28.0f - tp_w * 0.5f, 35.0f, 12.5f,
                     (app->turns > lv->par) ? 0xB45309u : 0x2E3440u, 1.0f, turn_buf);

    /* ── Board Tray ─────────────────────────────────────────────────────── */
    Rect bb = lay.board_box;
    Rect bi = lay.board_inner;
    bb.x += shx; bb.y += shy;
    bi.x += shx; bi.y += shy;
    float ts = lay.tile_sz;

    emit_shadow(dl, bb.x + 2.0f, bb.y + 14.0f, bb.w, bb.h, 22.0f, 22.0f, 0.28f);
    emit_rect(dl, bb.x, bb.y + 7.0f, bb.w, bb.h, 20.0f, rgba(0x1D2129u, 1.0f));
    emit_rect_b(dl, bb.x, bb.y, bb.w, bb.h, 20.0f, 2.0f,
                rgba(0x2E3440u, 1.0f), rgba(0x434B5Bu, 1.0f));
    emit_rect(dl, bi.x - 4.0f, bi.y - 4.0f, bi.w + 8.0f, bi.h + 8.0f, 10.0f, rgba(0x212630u, 1.0f));

    bool has_plate = false, has_door = false;
    float plate_cx = 0.0f, plate_cy = 0.0f, door_cx = 0.0f, door_cy = 0.0f;
    for (uint8_t y = 0u; y < app->h; ++y) {
        for (uint8_t x = 0u; x < app->w; ++x) {
            uint8_t tile = app->tiles[y * app->w + x];
            float cx = bi.x + (x + 0.5f) * ts;
            float cy = bi.y + (y + 0.5f) * ts;
            if (tile == TILE_PLATE) { has_plate = true; plate_cx = cx; plate_cy = cy; }
            if (tile == TILE_DOOR)  { has_door = true;  door_cx = cx;  door_cy = cy; }
        }
    }

    /* Floor tiles */
    for (uint8_t y = 0u; y < app->h; ++y) {
        for (uint8_t x = 0u; x < app->w; ++x) {
            if (app->tiles[y * app->w + x] == TILE_VOID) continue;
            float tx = bi.x + x * ts;
            float ty = bi.y + y * ts;
            Col fl = (((x + y) & 1u) != 0u) ? rgba(0xEBE2D1u, 1.0f) : rgba(0xF3ECDEu, 1.0f);
            emit_rect(dl, tx + 1.5f, ty + 1.5f, ts - 3.0f, ts - 3.0f, 6.0f, fl);
        }
    }

    /* Plate -> Door clean elbow circuit wire with junction nodes */
    if (has_plate && has_door) {
        float wx0 = fminf(plate_cx, door_cx);
        float wx1 = fmaxf(plate_cx, door_cx);
        float wy = fmaxf(plate_cy, door_cy) + ts * 0.36f;
        Col wire_col = app->door_open
            ? (app->door_latched ? rgba(0xF59E0Bu, 0.95f) : rgba(0x28A971u, 0.92f))
            : rgba(0x9C8A6Cu, 0.45f);
        emit_rect(dl, plate_cx - 2.0f, plate_cy + ts * 0.22f, 4.0f, wy - (plate_cy + ts * 0.22f), 2.0f, wire_col);
        emit_rect(dl, door_cx - 2.0f, door_cy + ts * 0.22f, 4.0f, wy - (door_cy + ts * 0.22f), 2.0f, wire_col);
        emit_dash_h(dl, wx0, wy - 2.0f, wx1 - wx0, 4.0f, 16.0f,
                    app->door_open ? -t * 44.0f : 0.0f, wire_col);
        emit_circle(dl, plate_cx, wy, 4.0f, 4.0f, wire_col);
        emit_circle(dl, door_cx, wy, 4.0f, 4.0f, wire_col);
        if (app->door_open) {
            float pkt = fmodf(t * 0.75f, 1.0f);
            float px_w = plate_cx + (door_cx - plate_cx) * pkt;
            emit_glow(dl, px_w, wy, 7.0f, (Col){ wire_col.r, wire_col.g, wire_col.b, 0.5f });
            emit_circle(dl, px_w, wy, 3.0f, 3.0f, rgba(0xFFFDF8u, 1.0f));
        }
    }

    /* Ambient occlusion drop shadow below walls */
    for (uint8_t y = 1u; y < app->h; ++y) {
        for (uint8_t x = 0u; x < app->w; ++x) {
            uint8_t tile = app->tiles[y * app->w + x];
            if (tile == TILE_VOID || tile == TILE_WALL) continue;
            if (app->tiles[(y - 1u) * app->w + x] == TILE_WALL) {
                emit_rect(dl, bi.x + x * ts + 1.5f, bi.y + y * ts + 1.5f, ts - 3.0f, ts * 0.16f, 4.0f, rgba(0x1D2129u, 0.14f));
            }
        }
    }

    /* Live reactive loop queries: world reflects rule order BEFORE you even step! */
    bool spike_skipped = false;
    bool twice_move = false;
    bool cache_door = false;
    int  pos_goal = 99, pos_spike = 99;
    for (uint8_t ri = 0u; ri < app->num_rules; ++ri) {
        if (app->rules[ri] == RULE_GOAL && pos_goal == 99) pos_goal = ri;
        if (app->rules[ri] == RULE_SPIKE && pos_spike == 99) pos_spike = ri;
        if (ri + 1u < app->num_rules) {
            if (app->rules[ri] == RULE_SKIP && app->rules[ri + 1u] == RULE_SPIKE) spike_skipped = true;
            if (app->rules[ri] == RULE_TWICE && app->rules[ri + 1u] == RULE_MOVE) twice_move = true;
            if (app->rules[ri] == RULE_CACHE && app->rules[ri + 1u] == RULE_DOOR) cache_door = true;
        }
    }
    bool goal_beats_spike = (pos_goal < pos_spike);

    /* Special tiles & 2.5D extruded walls */
    for (uint8_t y = 0u; y < app->h; ++y) {
        for (uint8_t x = 0u; x < app->w; ++x) {
            uint8_t tile = app->tiles[y * app->w + x];
            if (tile == TILE_VOID || tile == TILE_FLOOR) continue;
            float tx = bi.x + x * ts;
            float ty = bi.y + y * ts;
            float cx = tx + ts * 0.5f;
            float cy = ty + ts * 0.5f;

            if (tile == TILE_WALL) {
                float lift = ts * 0.14f;
                emit_rect(dl, tx + 2.0f, ty + 6.0f, ts - 2.0f, ts - 2.0f, 7.0f, rgba(0x1D2129u, 0.25f));
                emit_rect(dl, tx + 1.5f, ty + 1.5f, ts - 3.0f, ts - 3.0f, 7.0f, rgba(0x313744u, 1.0f));
                emit_rect_b(dl, tx + 1.5f, ty + 1.5f - lift * 0.35f, ts - 3.0f, ts - 3.0f - lift * 0.75f,
                            7.0f, 1.2f, rgba(0x475061u, 1.0f), rgba(0x5B6579u, 0.7f));
            } else if (tile == TILE_PLATE) {
                bool on = app->door_open;
                Col ring_c = on ? rgba(0xE09F3Eu, 1.0f) : rgba(0xB48741u, 0.9f);
                emit_circle(dl, cx, cy, ts * 0.32f, ts * 0.32f, rgba(0x3B3328u, 0.20f));
                emit_circle(dl, cx, cy - (on ? 0.0f : 2.0f), ts * 0.26f, ts * 0.26f, ring_c);
                emit_circle(dl, cx, cy - (on ? 0.0f : 2.0f), ts * 0.12f, ts * 0.12f,
                            on ? rgba(0xFFF3C4u, 1.0f) : rgba(0x7A5925u, 0.6f));
                if (cache_door) {
                    emit_ring(dl, cx, cy - (on ? 0.0f : 2.0f), ts * 0.38f, 2.2f, rgba(0xF59E0Bu, 0.85f));
                }
            } else if (tile == TILE_DOOR) {
                if (!app->door_open) {
                    emit_rect(dl, tx + 4.0f, ty + 4.0f, ts - 8.0f, ts - 8.0f, 7.0f, rgba(0x3D4452u, 1.0f));
                    emit_rect_b(dl, tx + 6.0f, ty + 6.0f, ts - 12.0f, ts - 12.0f, 5.0f, 2.0f,
                                rgba(0x505B6Eu, 1.0f), rgba(0xC98A2Cu, 0.95f));
                    emit_rect(dl, cx - ts * 0.18f, ty + 14.0f, 5.0f, ts - 28.0f, 2.0f, rgba(0xE5B24Cu, 0.95f));
                    emit_rect(dl, cx + ts * 0.18f - 5.0f, ty + 14.0f, 5.0f, ts - 28.0f, 2.0f, rgba(0xE5B24Cu, 0.95f));
                } else {
                    float pulse = 0.5f + 0.5f * sinf(t * 4.5f);
                    Col rail = app->door_latched ? rgba(0xE59A1Au, 0.92f) : rgba(0x28A971u, 0.85f);
                    if (app->door_latched) {
                        emit_glow(dl, cx, cy, ts * (0.44f + 0.05f * pulse), rgba(0xF59E0Bu, 0.22f));
                    }
                    emit_rect_b(dl, tx + 8.0f, ty + 8.0f, ts - 16.0f, ts - 16.0f, 6.0f, 2.0f,
                                rgba(0xE3ECE6u, 0.55f), rail);
                    emit_rect(dl, tx + 4.0f, ty + 4.0f, ts - 8.0f, 8.0f, 3.0f, rail);
                    emit_rect(dl, tx + 4.0f, ty + ts - 12.0f, ts - 8.0f, 8.0f, 3.0f, rail);
                    if (app->door_latched) {
                        text_draw_center(g_bold, cx, cy, 10.5f, 0xB45309u, 0.95f, "LOCK");
                    }
                }
            } else if (tile == TILE_BELT_R || tile == TILE_BELT_L || tile == TILE_BELT_U || tile == TILE_BELT_D) {
                emit_rect(dl, tx + 4.0f, ty + 4.0f, ts - 8.0f, ts - 8.0f, 6.0f, rgba(0x3A4F63u, 0.95f));
                float ang = (tile == TILE_BELT_R) ? 0.0f
                          : (tile == TILE_BELT_L) ? 3.1415926f
                          : (tile == TILE_BELT_U) ? -1.5707963f : 1.5707963f;
                float shift = fmodf(t * 24.0f, 18.0f) - 9.0f;
                float ox = cosf(ang) * shift * 0.45f;
                float oy = sinf(ang) * shift * 0.45f;
                emit_chevron(dl, cx + ox - cosf(ang) * ts * 0.14f, cy + oy - sinf(ang) * ts * 0.14f,
                             ts * 0.22f, ang, rgba(0x93C5FDu, 0.65f));
                emit_chevron(dl, cx + ox + cosf(ang) * ts * 0.14f, cy + oy + sinf(ang) * ts * 0.14f,
                             ts * 0.22f, ang, rgba(0xEFF6FFu, 0.94f));
            }

            if (tile == TILE_SPIKE || tile == TILE_SPIKE_GOAL) {
                if (spike_skipped) {
                    /* Flat retracted safe socket when SKIP disables SPIKE! */
                    emit_circle(dl, cx, cy, ts * 0.28f, ts * 0.28f, rgba(0x8E8578u, 0.22f));
                    emit_ring(dl, cx, cy, ts * 0.26f, 2.0f, rgba(0x6C5B7Bu, 0.55f));
                    emit_rect(dl, cx - ts * 0.12f, cy - 1.5f, ts * 0.24f, 3.0f, 1.5f, rgba(0x6C5B7Bu, 0.65f));
                } else {
                    Col sc = rgba(0xD63B4Bu, 1.0f);
                    Col srim = rgba(0xFFE1E4u, 0.75f);
                    emit_circle(dl, cx, cy, ts * 0.30f, ts * 0.30f, rgba(0xD63B4Bu, 0.16f));
                    float pulse = 1.0f + 0.04f * sinf(t * 4.5f + x * 1.1f);
                    float spike_r = (tile == TILE_SPIKE_GOAL) ? ts * 0.44f : ts * 0.36f;
                    emit_spike(dl, cx, cy, spike_r * pulse, sc, srim);
                    if (tile == TILE_SPIKE) {
                        emit_circle(dl, cx, cy, ts * 0.09f, ts * 0.09f, rgba(0x3B1117u, 0.85f));
                    }
                }
            }
            if (tile == TILE_GOAL || tile == TILE_SPIKE_GOAL) {
                float pulse = 0.5f + 0.5f * sinf(t * 3.8f);
                float gscale = (tile == TILE_SPIKE_GOAL) ? (goal_beats_spike ? 0.90f : 0.76f) : 1.0f;
                emit_glow(dl, cx, cy, ts * (0.45f + 0.08f * pulse) * gscale, rgba(0x2FB87Au, 0.25f));
                emit_ring(dl, cx, cy, ts * (0.36f + 0.03f * pulse) * gscale, goal_beats_spike ? 3.4f : 2.8f, rgba(0x28A971u, 0.96f));
                emit_diamond(dl, cx, cy, ts * 0.22f * gscale, ts * 0.22f * gscale, 0.0f, rgba(0x2FB87Au, 1.0f), rgba(0x2FB87Au, 1.0f));
                emit_diamond(dl, cx, cy, ts * 0.09f * gscale, ts * 0.09f * gscale, 0.0f, rgba(0xECFFF5u, 1.0f), rgba(0xECFFF5u, 1.0f));
                for (int m = 0; m < 3; ++m) {
                    float mp = fmodf(t * 0.45f + m * 0.33f, 1.0f);
                    float mx = cx + sinf(mp * 6.283f + m * 2.1f) * ts * 0.22f;
                    float my = cy - mp * ts * 0.46f + ts * 0.12f;
                    float ma = sinf(mp * 3.14159f) * 0.85f;
                    emit_diamond(dl, mx, my, 3.0f, 3.0f, 0.0f, rgba(0x34D399u, ma), rgba(0x34D399u, ma));
                }
            }
        }
    }

    /* Pushable oak boxes */
    for (uint8_t i = 0u; i < app->num_boxes; ++i) {
        float bx = bi.x + (app->vis_bx[i] + 0.5f) * ts;
        float by = bi.y + (app->vis_by[i] + 0.5f) * ts;
        float bs = ts * 0.72f;
        emit_shadow(dl, bx - bs * 0.5f, by - bs * 0.5f + 5.0f, bs, bs, 10.0f, 8.0f, 0.28f);
        emit_rect(dl, bx - bs * 0.5f, by - bs * 0.5f + 3.0f, bs, bs, 9.0f, rgba(0xA66E1Eu, 1.0f));
        emit_rect_b(dl, bx - bs * 0.5f, by - bs * 0.5f - 2.0f, bs, bs, 9.0f, 2.0f,
                    rgba(0xE09F3Eu, 1.0f), rgba(0xF6C667u, 0.92f));
        emit_rect(dl, bx - bs * 0.25f, by - bs * 0.25f - 2.0f, bs * 0.50f, bs * 0.50f, 5.0f, rgba(0xC48326u, 0.52f));
        emit_rect(dl, bx - bs * 0.10f, by - bs * 0.10f - 2.0f, bs * 0.20f, bs * 0.20f, 3.0f, rgba(0xFDE68Au, 0.45f));
    }

    /* Player ceramic pawn */
    {
        float hop = sinf(app->hop_t * 3.1415926f);
        float bump = sinf(app->bump_t * 3.1415926f) * 9.0f;
        float bob = sinf(t * 4.2f) * 1.8f;
        float px = bi.x + (app->vis_px + 0.5f) * ts + app->bump_dx * bump;
        float py = bi.y + (app->vis_py + 0.5f) * ts + app->bump_dy * bump;
        float jump_y = hop * ts * 0.18f + (app->status == STATUS_WON ? fabsf(sinf(t * 7.0f)) * 10.0f : 0.0f);
        float sx = 1.0f + hop * 0.10f - fabsf(app->hop_t - 0.5f) * 0.04f;
        float sy = 1.0f - hop * 0.08f;
        if (app->status == STATUS_DEAD) { sx = 1.25f; sy = 0.65f; }

        float pw = ts * 0.62f * sx;
        float ph = ts * 0.62f * sy;
        emit_circle(dl, px, py + ts * 0.20f, pw * (0.46f - hop * 0.08f), pw * 0.17f, rgba(0x1D2129u, 0.30f));

        float draw_y = py - jump_y + bob - ts * 0.04f;
        Col body_top = (app->status == STATUS_DEAD) ? rgba(0x8C3A41u, 1.0f)
                     : (app->status == STATUS_WON)  ? rgba(0x2FB87Au, 1.0f)
                     : rgba(0xEE6450u, 1.0f);
        Col body_side = (app->status == STATUS_DEAD) ? rgba(0x5E2228u, 1.0f)
                      : (app->status == STATUS_WON)  ? rgba(0x1D8556u, 1.0f)
                      : rgba(0xBD3D2Cu, 1.0f);

        emit_rect(dl, px - pw * 0.5f, draw_y - ph * 0.5f + 6.0f, pw, ph, pw * 0.34f, body_side);
        emit_rect_b(dl, px - pw * 0.5f, draw_y - ph * 0.5f, pw, ph, pw * 0.34f, 2.0f, body_top, rgba(0xFFE3DCu, 0.55f));
        emit_rect(dl, px - pw * 0.28f, draw_y - ph * 0.36f, pw * 0.40f, ph * 0.14f, ph * 0.07f, rgba(0xFFFFFFu, 0.38f));

        float ex = px + app->face_x * pw * 0.12f;
        float ey = draw_y + app->face_y * ph * 0.08f + ph * 0.03f;
        emit_rect(dl, ex - pw * 0.28f, ey - ph * 0.13f, pw * 0.56f, ph * 0.26f, ph * 0.12f, rgba(0x252A34u, 0.90f));
        if (app->status == STATUS_DEAD) {
            text_draw_center(g_bold, ex - pw * 0.12f, ey, 9.5f, 0xFF9AA2u, 1.0f, "X");
            text_draw_center(g_bold, ex + pw * 0.12f, ey, 9.5f, 0xFF9AA2u, 1.0f, "X");
        } else {
            float blink = (fmodf(t, 3.7f) < 0.10f) ? 0.35f : 1.0f;
            emit_circle(dl, ex - pw * 0.12f, ey, pw * 0.06f, ph * 0.065f * blink, rgba(0xFFFDF8u, 1.0f));
            emit_circle(dl, ex + pw * 0.12f, ey, pw * 0.06f, ph * 0.065f * blink, rgba(0xFFFDF8u, 1.0f));
        }
        if (twice_move && app->status == STATUS_PLAYING) {
            float bx_p = px + pw * 0.36f;
            float by_p = draw_y - ph * 0.44f + sinf(t * 6.0f) * 1.5f;
            emit_rect_b(dl, bx_p - 12.0f, by_p - 8.5f, 24.0f, 17.0f, 5.0f, 1.5f,
                        rgba(0x2A9D8Fu, 1.0f), rgba(0xFFFDF8u, 0.9f));
            text_draw_center(g_bold, bx_p, by_p, 9.5f, 0xFFFDF8u, 1.0f, "2X");
        }
    }
    if (app->status == STATUS_PLAYING) {
        char title_buf[64];
        snprintf(title_buf, sizeof(title_buf), "LVL %02u  ·  %s", (unsigned)(app->level_idx + 1u), lv->name);
        text_draw_center(g_bold, bb.x + bb.w * 0.5f, bb.y + bb.h + 28.0f, 18.0f, 0x2E3440u, 1.0f, title_buf);
        if (app->show_hint) {
            text_draw_center(g_body, bb.x + bb.w * 0.5f, bb.y + bb.h + 50.0f, 12.5f, 0x6D6557u, 0.95f, lv->hint);
        }
        /* Subtle clickable HINT pill */
        bool hhov = (app->hover_btn == 4);
        emit_rect_b(dl, lay.btn_hint.x, lay.btn_hint.y, lay.btn_hint.w, lay.btn_hint.h, 8.0f, 1.2f,
                    hhov ? rgba(0xEAE2D3u, 1.0f) : rgba(0xFAF5EAu, 0.85f), rgba(0xCFC5B3u, 1.0f));
        text_draw_center(g_bold, lay.btn_hint.x + lay.btn_hint.w * 0.5f, lay.btn_hint.y + lay.btn_hint.h * 0.5f,
                         10.5f, app->show_hint ? 0x2E3440u : 0x8A8172u, 1.0f, app->show_hint ? "HINT ON" : "HINT ?");
    } else if (app->status == STATUS_DEAD) {
        Rect b = lay.btn_next;
        b.x -= 24.0f; b.w += 48.0f;
        emit_shadow(dl, b.x, b.y + 5.0f, b.w, b.h, 12.0f, 8.0f, 0.24f);
        emit_rect_b(dl, b.x, b.y, b.w, b.h, 12.0f, 2.0f, rgba(0xD63B4Bu, 1.0f), rgba(0x9E212Eu, 1.0f));
        text_draw_center(g_bold, b.x + b.w * 0.5f, b.y + b.h * 0.5f, 14.0f, 0xFFFDF8u, 1.0f, "SPIKED!   Z UNDO  ·  R RESET");
    } else if (app->status == STATUS_WON) {
        Rect b = lay.btn_next;
        bool nhov = (app->hover_btn == 3);
        bool got_star = (app->turns <= lv->par);
        bool all_done = app_all_cleared(app) && (app->level_idx + 1u == PATCH_MAX_LEVELS);
        b.x -= 26.0f; b.w += 52.0f;
        emit_shadow(dl, b.x, b.y + 5.0f, b.w, b.h, 13.0f, 10.0f, 0.26f);
        emit_rect_b(dl, b.x, b.y, b.w, b.h, 13.0f, 2.0f,
                    nhov ? rgba(0x229965u, 1.0f) : rgba(0x28A971u, 1.0f), rgba(0x1B7A50u, 1.0f));
        char win_buf[64];
        if (all_done) {
            snprintf(win_buf, sizeof(win_buf), "ALL %u CLEAR (%u/%u STARS)  REPLAY",
                     (unsigned)PATCH_MAX_LEVELS, (unsigned)app_count_stars(app), (unsigned)PATCH_MAX_LEVELS);
        } else {
            snprintf(win_buf, sizeof(win_buf), "%s  %u/%u  ·  NEXT  >",
                     got_star ? "PAR!" : "CLEARED!", (unsigned)app->turns, (unsigned)lv->par);
        }
        text_draw_center(g_bold, b.x + b.w * 0.5f, b.y + b.h * 0.5f, 13.5f, 0xFFFDF8u, 1.0f, win_buf);
        if (got_star && !all_done) {
            emit_diamond(dl, b.x + 20.0f, b.y + b.h * 0.5f, 6.5f, 6.5f, 0.0f,
                         rgba(0xFCD34Du, 1.0f), rgba(0xFFFBEB, 1.0f));
        }
    }

    /* ── Right Panel: TICK LOOP card ────────────────────────────────────── */
    Rect pb = lay.panel_box;
    emit_shadow(dl, pb.x + 2.0f, pb.y + 12.0f, pb.w, pb.h, 20.0f, 18.0f, 0.16f);
    emit_rect(dl, pb.x, pb.y + 5.0f, pb.w, pb.h, 18.0f, rgba(0xCFC5B3u, 1.0f));
    emit_rect_b(dl, pb.x, pb.y, pb.w, pb.h, 18.0f, 2.0f,
                rgba(0xFAF6EEu, 0.98f), rgba(0xD6CCBAu, 1.0f));

    float led_pulse = 0.65f + 0.35f * sinf(t * 5.0f);
    Col led_c = (app->status == STATUS_DEAD) ? rgba(0xD63B4Bu, 1.0f)
              : (app->status == STATUS_WON)  ? rgba(0x28A971u, 1.0f)
              : rgba(0x2FB87Au, led_pulse);
    emit_circle(dl, pb.x + 28.0f, pb.y + 33.0f, 5.5f, 5.5f, led_c);
    text_draw(g_bold, pb.x + 42.0f, pb.y + 21.0f, 21.0f, 0x2B303Au, 1.0f, "TICK LOOP");

    char steps_buf[24];
    snprintf(steps_buf, sizeof(steps_buf), "%u STEPS", (unsigned)app->num_rules);
    text_draw_right(g_body, pb.x + pb.w - 22.0f, pb.y + 26.0f, 12.0f, 0x807768u, 1.0f, steps_buf);
    emit_rect(dl, pb.x + 20.0f, pb.y + 55.0f, pb.w - 40.0f, 1.5f, 0.75f, rgba(0xE0D7C7u, 1.0f));

    /* Execution trace comet sweep */
    int trace_slot = -1;
    if (app->trace_timer > 0.0f && app->trace_seq_count > 0u) {
        float prog = 1.0f - (app->trace_timer / 0.72f);
        float fslot = prog * (float)app->trace_seq_count * 1.35f;
        trace_slot = (int)floorf(fslot);
        if (trace_slot >= 0 && trace_slot < (int)app->num_rules) {
            Rect r0 = lay.rule_rects[0];
            float stride = (app->num_rules > 1u) ? (lay.rule_rects[1].y - r0.y) : r0.h;
            float comet_y = r0.y + r0.h * 0.5f + fslot * stride;
            float max_y = lay.rule_rects[app->num_rules - 1u].y + r0.h * 0.5f;
            if (comet_y <= max_y + 4.0f) {
                Col cc = rule_accent((RuleKind)app->rules[trace_slot]);
                emit_glow(dl, r0.x - 12.0f, comet_y, 9.0f, (Col){ cc.r, cc.g, cc.b, 0.45f });
                emit_circle(dl, r0.x - 12.0f, comet_y, 4.0f, 4.0f, cc);
            }
        } else {
            trace_slot = -1;
        }
    }

    /* Modifier scope brackets with crisp downward pointer head */
    for (uint8_t i = 0u; i + 1u < app->num_rules; ++i) {
        RuleKind rk = (RuleKind)app->rules[i];
        if (!app_rule_is_modifier(rk)) continue;
        Rect r0 = lay.rule_rects[i];
        Rect r1 = lay.rule_rects[i + 1u];
        Col ac = rule_accent(rk);
        float bx = r0.x - 11.0f;
        float y0 = r0.y + r0.h * 0.5f;
        float y1 = r1.y + r1.h * 0.5f;
        emit_rect(dl, bx, y0, 3.5f, y1 - y0, 1.75f, ac);
        emit_rect(dl, bx, y0 - 1.75f, 11.0f, 3.5f, 1.75f, ac);
        emit_rect(dl, bx, y1 - 1.75f, 9.0f, 3.5f, 1.75f, ac);
        emit_chevron(dl, r1.x - 3.0f, y1, 5.5f, 0.0f, ac);
    }

    /* Rule chips (non-dragged first, dragged chip floating on top) */
    for (int pass = 0; pass < 2; ++pass) {
        for (uint8_t i = 0u; i < app->num_rules; ++i) {
            bool is_drag = (app->dragging && app->drag_rule == (int8_t)i);
            if ((pass == 0) == is_drag) continue;

            RuleKind rk = (RuleKind)app->rules[i];
            Col ac = rule_accent(rk);
            Rect r = lay.rule_rects[i];
            float y_base = lay.rule_rects[0].y;
            float stride = (app->num_rules > 1u) ? (lay.rule_rects[1].y - lay.rule_rects[0].y) : r.h;
            r.y = is_drag ? (app->drag_y - app->drag_offset_y) : (y_base + app->rule_vis_y[i] * stride);

            bool is_sel = (app->selected_rule == (int8_t)i);
            bool is_hov = (app->hover_rule == (int8_t)i);
            bool is_traced = (trace_slot == (int)i);
            uint8_t tk = app->trace[i];
            bool skipped_now = (i > 0u && app->rules[i - 1u] == RULE_SKIP);
            bool paired_mod = (i > 0u && app_rule_is_modifier((RuleKind)app->rules[i - 1u]));
            float flash = app->rule_swap_flash[i];

            if (is_drag) {
                r.x -= 2.0f; r.w += 4.0f;
                emit_shadow(dl, r.x, r.y + 8.0f, r.w, r.h, 13.0f, 14.0f, 0.28f);
            } else if (is_sel) {
                emit_shadow(dl, r.x, r.y + 5.0f, r.w, r.h, 12.0f, 9.0f, 0.20f);
            } else {
                emit_rect(dl, r.x, r.y + 3.0f, r.w, r.h, 11.0f, rgba(0xD9D0BFu, 1.0f));
            }

            Col chip_fill = is_drag   ? rgba(0xFFFDF8u, 1.0f)
                          : is_sel    ? mix_col(rgba(0xFFFDF8u, 1.0f), ac, 0.13f)
                          : is_traced ? mix_col(rgba(0xFFFDF8u, 1.0f), ac, 0.22f)
                          : flash > 0.05f ? mix_col(rgba(0xFFFFFFu, 0.99f), ac, flash * 0.16f)
                          : is_hov    ? rgba(0xFFFBF3u, 1.0f)
                          : skipped_now ? rgba(0xECE5D8u, 0.94f)
                          : rgba(0xFFFFFFu, 0.99f);
            Col chip_bord = (is_sel || is_drag || is_traced) ? ac
                          : paired_mod ? mix_col(rgba(0xDDD4C3u, 1.0f), rule_accent((RuleKind)app->rules[i - 1u]), 0.65f)
                          : is_hov ? mix_col(rgba(0xD4CBB9u, 1.0f), ac, 0.45f)
                          : rgba(0xDDD4C3u, 1.0f);

            emit_rect_b(dl, r.x, r.y, r.w, r.h, 11.0f, (is_sel || is_drag || is_traced) ? 2.6f : 1.5f, chip_fill, chip_bord);

            /* Left step index badge */
            float bw = 38.0f;
            emit_rect(dl, r.x + 6.0f, r.y + 6.0f, bw, r.h - 12.0f, 8.0f,
                      skipped_now ? rgba(0xAEA596u, 0.55f) : ac);
            char idx_buf[4];
            snprintf(idx_buf, sizeof(idx_buf), "%u", (unsigned)(i + 1u));
            text_draw_center(g_bold, r.x + 6.0f + bw * 0.5f, r.y + r.h * 0.5f, 16.5f, 0xFFFDF8u, 1.0f, idx_buf);

            /* Icon */
            float icon_cx = r.x + 62.0f;
            float icon_cy = r.y + r.h * 0.5f;
            emit_rule_icon(dl, rk, icon_cx, icon_cy, fminf(24.0f, r.h * 0.44f),
                           skipped_now ? rgba(0x9E9587u, 0.65f) : ac);

            /* Title + Subtitle */
            float text_x = r.x + 86.0f;
            uint32_t tc = skipped_now ? 0x8D8475u : 0x2B303Au;
            float title_px = fminf(18.5f, r.h * 0.30f);
            float desc_px  = fminf(11.5f, r.h * 0.19f);
            text_draw(g_bold, text_x, r.y + r.h * 0.18f, title_px, tc, skipped_now ? 0.85f : 1.0f, app_rule_label(rk));
            text_draw(g_body, text_x, r.y + r.h * 0.56f, desc_px, 0x766D5Eu, 0.95f, app_rule_desc(rk));

            if (skipped_now) {
                float tw = text_measure(g_bold, app_rule_label(rk), title_px);
                emit_rect(dl, text_x - 2.0f, r.y + r.h * 0.18f + title_px * 0.62f, tw + 4.0f, 2.4f, 1.2f, rgba(0x6C5B7Bu, 0.85f));
            }

            /* Status / trace pill */
            const char *badge = NULL;
            Col badge_c = ac;
            if (tk == TRACE_KILL)       { badge = "HIT";   badge_c = rgba(0xD63B4Bu, 1.0f); }
            else if (tk == TRACE_WIN)   { badge = "WIN";   badge_c = rgba(0x28A971u, 1.0f); }
            else if (tk == TRACE_SKIP)  { badge = "SKIP";  badge_c = rgba(0x6C5B7Bu, 1.0f); }
            else if (tk == TRACE_TWICE) { badge = "2X";    badge_c = rgba(0x2A9D8Fu, 1.0f); }
            else if (tk == TRACE_CACHE) { badge = "LATCH"; badge_c = rgba(0xD97706u, 1.0f); }
            else if (skipped_now)       { badge = "OFF";   badge_c = rgba(0x8D8475u, 0.8f); }
            else if (app->selected_rule >= 0 && app->selected_rule != (int8_t)i && is_hov && !app->dragging) {
                badge = "SWAP";
                badge_c = rgba(0xE85D4Au, 0.92f);
            }

            if (badge) {
                float pw_b = text_measure(g_bold, badge, 10.5f) + 14.0f;
                float bx = r.x + r.w - pw_b - 22.0f;
                emit_rect(dl, bx, r.y + r.h * 0.5f - 10.0f, pw_b, 20.0f, 6.0f, badge_c);
                text_draw_center(g_bold, bx + pw_b * 0.5f, r.y + r.h * 0.5f, 10.5f, 0xFFFDF8u, 1.0f, badge);
            }

            /* Grip dots */
            float gx = r.x + r.w - 13.0f;
            float gy = r.y + r.h * 0.5f;
            Col dc = is_hov || is_drag ? ac : rgba(0xBDB3A1u, 0.95f);
            emit_circle(dl, gx, gy - 7.0f, 2.0f, 2.0f, dc);
            emit_circle(dl, gx, gy,        2.0f, 2.0f, dc);
            emit_circle(dl, gx, gy + 7.0f, 2.0f, 2.0f, dc);
        }
    }

    /* Undo / Reset buttons */
    bool uhov = (app->hover_btn == 1);
    bool rhov = (app->hover_btn == 2);
    emit_rect_b(dl, lay.btn_undo.x, lay.btn_undo.y, lay.btn_undo.w, lay.btn_undo.h, 9.0f, 1.5f,
                (uhov && app->undo_len) ? rgba(0xE6DDCDu, 1.0f) : rgba(0xEFE8DAu, 1.0f),
                app->undo_len ? rgba(0xC9BDAAu, 1.0f) : rgba(0xDED5C5u, 1.0f));
    text_draw_center(g_bold, lay.btn_undo.x + lay.btn_undo.w * 0.5f, lay.btn_undo.y + 17.0f,
                     12.0f, app->undo_len ? 0x2B303Au : 0x9C9385u, 1.0f, "Z  UNDO");

    emit_rect_b(dl, lay.btn_reset.x, lay.btn_reset.y, lay.btn_reset.w, lay.btn_reset.h, 9.0f, 1.5f,
                rhov ? rgba(0xE6DDCDu, 1.0f) : rgba(0xEFE8DAu, 1.0f), rgba(0xC9BDAAu, 1.0f));
    text_draw_center(g_bold, lay.btn_reset.x + lay.btn_reset.w * 0.5f, lay.btn_reset.y + 17.0f,
                     12.0f, 0x2B303Au, 1.0f, "R  RESET");

    /* Particles */
    for (uint32_t i = 0u; i < app->particle_count; ++i) {
        const Particle *pt = &app->particles[i];
        float a = pt->life / (pt->max_life > 0.001f ? pt->max_life : 1.0f);
        float sz = pt->size * (0.4f + 0.6f * a);
        emit_rect(dl, pt->x - sz * 0.5f, pt->y - sz * 0.5f, sz, sz, sz * 0.3f, (Col){ pt->r, pt->g, pt->b, a });
    }

    /* Bottom control legend */
    text_draw_center(g_body, w * 0.5f, h - 22.0f, 12.0f, 0x6F685Bu, 0.95f,
                     "WASD / Arrows  Move   ·   Drag / Click Rules  Swap   ·   Q / E  Reorder   ·   Z  Undo   ·   R  Reset   ·   M  SFX   ·   1-9,0  Level");
}

int main(int argc, char **argv) {
    const char *shot_path = NULL;
    uint32_t width = 1280u, height = 720u;
    uint32_t frame_limit = 0u;
    uint32_t start_level = 0u;
    bool validate = true;
    bool demo_patch = false;

    for (int a = 1; a < argc; ++a) {
        if (!strcmp(argv[a], "--shot") && a + 1 < argc)          shot_path   = argv[++a];
        else if (!strcmp(argv[a], "--width") && a + 1 < argc)    width       = (uint32_t)atoi(argv[++a]);
        else if (!strcmp(argv[a], "--height") && a + 1 < argc)   height      = (uint32_t)atoi(argv[++a]);
        else if (!strcmp(argv[a], "--frames") && a + 1 < argc)   frame_limit = (uint32_t)atoi(argv[++a]);
        else if (!strcmp(argv[a], "--level") && a + 1 < argc)    start_level = (uint32_t)atoi(argv[++a]);
        else if (!strcmp(argv[a], "--validate") && a + 1 < argc) validate    = atoi(argv[++a]) != 0;
        else if (!strcmp(argv[a], "--demo"))                     demo_patch  = true;
    }
    if (!frame_limit) frame_limit = shot_path ? 4u : UINT32_MAX;

    Gpu *g = gpu_create(&(GpuDesc){
        .name              = "patch_game",
        .width             = width,
        .height            = height,
        .enable_validation = validate,
        .vsync             = true,
    });
    Platform *win = platform_create(&(PlatformDesc){
        .title    = "PATCH",
        .width    = width,
        .height   = height,
        .headless = shot_path != NULL,
    });
    MuInputState *input = platform_input(win);
    if (!shot_path) {
        gpu_set_surface(g, platform_create_surface(win, gpu_raw_instance(g)));
    }

    ShaderId bg_vs = shader_load(g, &(ShaderDesc){ .path = "shaders/main.slang", .entry = "bg_vs", .stage = STAGE_VERTEX });
    ShaderId bg_fs = shader_load(g, &(ShaderDesc){ .path = "shaders/main.slang", .entry = "bg_fs", .stage = STAGE_FRAGMENT });
    ShaderId ui_vs = shader_load(g, &(ShaderDesc){ .path = "shaders/main.slang", .entry = "ui_vs", .stage = STAGE_VERTEX });
    ShaderId ui_fs = shader_load(g, &(ShaderDesc){ .path = "shaders/main.slang", .entry = "ui_fs", .stage = STAGE_FRAGMENT });
    Pipe bg_pipe = pipe_create(g, &(PipeDesc){ .name = "bg", .vertex = bg_vs, .fragment = bg_fs });
    Pipe ui_pipe = pipe_create(g, &(PipeDesc){ .name = "ui", .vertex = ui_vs, .fragment = ui_fs });

    DrawState bg_state = {
        .samples = 1u, .blend = BLEND_OPAQUE, .depth_compare = CMP_ALWAYS,
        .depth_write = 0u, .cull = CULL_NONE, .topology = TOPO_TRI, .write_mask = 0xffffu,
    };
    DrawState ui_state = {
        .samples = 1u, .blend = BLEND_ALPHA, .depth_compare = CMP_ALWAYS,
        .depth_write = 0u, .cull = CULL_NONE, .topology = TOPO_TRI, .write_mask = 0xffffu,
    };

    Image shot_img = IMAGE_NIL;
    if (shot_path) {
        shot_img = image_create(g, &(ImageDesc){
            .name   = "shot",
            .format = FMT_RGBA8_UNORM,
            .usage  = IMG_ATTACH | IMG_XFER_SRC,
        });
    }

    Fg *fg = fg_create(g);
    g_bold = text_create(g, &(TextDesc){
        .ttf_path    = "/usr/share/fonts/noto/NotoSans-Bold.ttf",
        .shader_path = "shaders/text.slang",
        .atlas_px    = 48.0f,
        .atlas_size  = 512u,
    });
    if (!g_bold) g_bold = text_create(g, NULL);
    g_body = text_create(g, &(TextDesc){
        .ttf_path    = "/usr/share/fonts/noto/NotoSans-Medium.ttf",
        .shader_path = "shaders/text.slang",
        .atlas_px    = 44.0f,
        .atlas_size  = 512u,
    });
    if (!g_body) g_body = g_bold;

    g_sfx = sfx_create(shot_path != NULL);

    AppState app;
    app_init(&app, 42u);
    if (!shot_path) load_progress(&app);
    if (start_level > 0u) app_load_level(&app, (uint8_t)(start_level % PATCH_MAX_LEVELS));
    if (demo_patch && app.level_idx == 0u) {
        app_swap_rules(&app, 1u, 2u);
        app_turn(&app, 1, 0);
        app_turn(&app, 1, 0);
    }
    uint16_t prev_cleared = app.cleared_mask;
    uint16_t prev_stars = app.star_mask;

    uint8_t *pixels = NULL;

    for (uint32_t f = 0u; f < frame_limit && platform_poll(win); ++f) {
        uint32_t ww = width, wh = height;
        if (!shot_path) {
            if (mu_input_key_pressed(input, MU_KEY_ESCAPE)) break;
            platform_size(win, &ww, &wh);
            gpu_resize(g, ww, wh);
            float fw = (float)(ww ? ww : 1u);
            float fh = (float)(wh ? wh : 1u);

            if (mu_input_key_pressed(input, MU_KEY_W) || mu_input_key_pressed(input, MU_KEY_UP))    app_turn(&app,  0, -1);
            if (mu_input_key_pressed(input, MU_KEY_S) || mu_input_key_pressed(input, MU_KEY_DOWN))  app_turn(&app,  0,  1);
            if (mu_input_key_pressed(input, MU_KEY_A) || mu_input_key_pressed(input, MU_KEY_LEFT))  app_turn(&app, -1,  0);
            if (mu_input_key_pressed(input, MU_KEY_D) || mu_input_key_pressed(input, MU_KEY_RIGHT)) app_turn(&app,  1,  0);

            if (mu_input_key_pressed(input, MU_KEY_Z) || mu_input_key_pressed(input, MU_KEY_BACKSPACE)) app_undo(&app);
            if (mu_input_key_pressed(input, MU_KEY_R)) app_reset_level(&app);
            if (mu_input_key_pressed(input, MU_KEY_H)) app.show_hint = !app.show_hint;
            if (mu_input_key_pressed(input, MU_KEY_M)) sfx_set_muted(g_sfx, !sfx_is_muted(g_sfx));
            if (mu_input_key_pressed(input, MU_KEY_N) ||
                (app.status == STATUS_WON && (mu_input_key_pressed(input, MU_KEY_ENTER) || mu_input_key_pressed(input, MU_KEY_SPACE)))) {
                app_next_level(&app);
            }
            if (mu_input_key_pressed(input, MU_KEY_TAB)) {
                app.selected_rule = (int8_t)((app.selected_rule + 1) % (int)app.num_rules);
            }
            if (mu_input_key_pressed(input, MU_KEY_Q)) app_move_selected(&app, -1);
            if (mu_input_key_pressed(input, MU_KEY_E)) app_move_selected(&app,  1);

            for (int k = 0; k < 9; ++k) {
                if (mu_input_key_pressed(input, (MuKey)(MU_KEY_1 + k))) app_load_level(&app, (uint8_t)k);
            }
            if (mu_input_key_pressed(input, MU_KEY_0)) app_load_level(&app, 9u);

            if (mu_input_mouse_pressed(input, MU_MOUSE_LEFT)) {
                Layout ml = app_compute_layout(&app, fw, fh);
                if (input->mouse_x >= ml.btn_mute.x && input->mouse_x <= ml.btn_mute.x + ml.btn_mute.w &&
                    input->mouse_y >= ml.btn_mute.y && input->mouse_y <= ml.btn_mute.y + ml.btn_mute.h) {
                    sfx_set_muted(g_sfx, !sfx_is_muted(g_sfx));
                } else {
                    app_pointer_down(&app, input->mouse_x, input->mouse_y, fw, fh);
                }
            }
            if (mu_input_mouse_down(input, MU_MOUSE_LEFT) || input->mouse_dx != 0.0f || input->mouse_dy != 0.0f) {
                app_pointer_move(&app, input->mouse_x, input->mouse_y, fw, fh);
            }
            if (mu_input_mouse_released(input, MU_MOUSE_LEFT)) app_pointer_up(&app, input->mouse_x, input->mouse_y, fw, fh);

            if (app.sfx_pending) {
                sfx_play_mask(g_sfx, app.sfx_pending);
                app.sfx_pending = 0u;
            }
            if (app.cleared_mask != prev_cleared || app.star_mask != prev_stars) {
                save_progress(&app);
                prev_cleared = app.cleared_mask;
                prev_stars = app.star_mask;
            }
        }

        float dt = shot_path ? (1.0f / 60.0f) : (input->dt > 0.0f && input->dt < 0.1f ? input->dt : (1.0f / 60.0f));
        app_step(&app, dt);

        if (!frame_begin(g)) {
            mu_sleep_ms(16);
            continue;
        }
        GpuInfo info = gpu_info(g);
        float fw = (float)(info.width ? info.width : 1u);
        float fh = (float)(info.height ? info.height : 1u);
        app.last_w = fw;
        app.last_h = fh;

        Range inst_r = arena_alloc(g, ARENA_TRANSIENT, MAX_INSTANCES * sizeof(Inst), 16u);
        Inst *dst = (Inst *)((uint8_t *)buffer_info(g, inst_r.buffer).mapped + inst_r.offset);
        uint64_t inst_addr = buffer_info(g, inst_r.buffer).address + inst_r.offset;

        DrawList dl = { .dst = dst, .count = 0u, .cap = MAX_INSTANCES };
        text_begin(g_bold);
        if (g_body != g_bold) text_begin(g_body);
        build_scene(&dl, &app, fw, fh);

        PatchPush pc = {
            .instances = inst_addr,
            .screen_w  = fw,
            .screen_h  = fh,
            .time      = app.elapsed_s,
            .count     = dl.count,
        };

        bool capture = shot_path && (f + 1u == frame_limit);
        fg_begin(fg);
        FgImage fg_out = capture
            ? fg_import_ex(fg, shot_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, false)
            : fg_swapchain(fg, frame_image(g));

        FG_PASS(fg, p, .name = "patch", .pipe = bg_pipe,
                .colors = { rt_clear(fg_out, 0.92f, 0.89f, 0.84f, 1.0f) },
                .has_side_effects = true) {
            set_state(p, bg_state);
            draw_push(p, pc, 3u, 1u);
            if (dl.count > 0u) {
                bind_pipe(p, ui_pipe);
                set_state(p, ui_state);
                draw_push(p, pc, 6u, dl.count);
            }
            text_flush(g_bold, g, p, fw, fh);
            if (g_body != g_bold) text_flush(g_body, g, p, fw, fh);
        }

        if (!fg_execute(fg, NULL)) {
            fprintf(stderr, "fg_execute failed: %s\n", gpu_error(g));
            frame_end(g);
            break;
        }
        frame_end(g);

        if (capture) {
            size_t bytes = (size_t)info.width * (size_t)info.height * 4u;
            pixels = (uint8_t *)realloc(pixels, bytes);
            Readback *rb = readback_image(g, SUB(shot_img), (DataSpan){ pixels, (uint32_t)bytes });
            readback_ready(g, rb, true);
            readback_release(g, rb);
            stbi_write_png(shot_path, (int)info.width, (int)info.height, 4, pixels, (int)info.width * 4);
            printf("wrote %s (%ux%u, %u instances)\n", shot_path, info.width, info.height, dl.count);
        }
    }

    gpu_wait_idle(g);
    free(pixels);
    sfx_destroy(g_sfx);
    g_sfx = NULL;
    if (g_body && g_body != g_bold) text_destroy(g, g_body);
    text_destroy(g, g_bold);
    g_bold = g_body = NULL;
    fg_destroy(fg);
    pipe_destroy(g, ui_pipe);
    pipe_destroy(g, bg_pipe);
    if (HANDLE_VALID(shot_img)) image_destroy(g, shot_img);
    gpu_destroy(g);
    platform_destroy(win);
    return 0;
}
