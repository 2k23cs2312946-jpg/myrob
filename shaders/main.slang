/* shaders/main.slang — PATCH procedural drafting desk + unified SDF/glyph renderer. */

struct Inst
{
    float4 rect;    /* xy = center px (top-left origin), zw = half-size px */
    float4 color;   /* primary fill RGBA (display-encoded sRGB-ish) */
    float4 color2;  /* border/glow RGBA */
    float4 params;  /* x = radius/angle, y = border/stroke, z = softness/pad, w = shape kind */
    uint4  glyph;   /* x = bits row 0..5 (30 bits), y = bits row 6 (5 bits) | flags */
};

struct Push
{
    Inst  *instances;
    float2 screen;
    float  time;
    uint   count;
};

[[vk::push_constant]] Push push;
[[vk::binding(0, 0)]] Texture2D         g_textures[];
[[vk::binding(1, 0)]] SamplerState      g_samplers[];
[[vk::binding(2, 0)]] RWTexture2D<float4> g_storage[];
[[vk::binding(3, 0)]] ByteAddressBuffer g_data;

static const float SHAPE_RECT    = 0.0;
static const float SHAPE_CIRCLE  = 1.0;
static const float SHAPE_DIAMOND = 2.0;
static const float SHAPE_CHEVRON = 3.0;
static const float SHAPE_GLYPH   = 4.0;
static const float SHAPE_RING    = 5.0;
static const float SHAPE_DASH_H  = 6.0;
static const float SHAPE_SHADOW  = 7.0;
static const float SHAPE_SPIKE   = 8.0;

float hash21(float2 p)
{
    p = frac(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return frac(p.x * p.y);
}

float sd_round_box(float2 p, float2 b, float r)
{
    float2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

float sd_diamond(float2 p, float2 b)
{
    float2 q = abs(p) / max(b, 0.001);
    return (q.x + q.y - 1.0) * min(b.x, b.y) * 0.70710678;
}

float2 px_to_clip(float2 px)
{
    float2 uv = px / max(push.screen, float2(1.0, 1.0));
    return float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
}

/* ========================================================================== */
/* Background pass: sunlit warm drafting paper with dot grid + soft grain     */
/* ========================================================================== */
struct BgOut
{
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
};

[shader("vertex")]
BgOut bg_vs(uint vid : SV_VertexID)
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    BgOut o;
    o.uv  = uv;
    o.pos = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.5, 1.0);
    return o;
}

[shader("fragment")]
float4 bg_fs(BgOut i) : SV_Target0
{
    float2 px = i.uv * push.screen;

    /* Warm sunlit linen paper gradient */
    float2 v = i.uv - float2(0.36, 0.30);
    v.x *= push.screen.x / max(push.screen.y, 1.0);
    float rad = length(v);

    float3 warm_light = float3(0.965, 0.945, 0.902);
    float3 warm_base  = float3(0.922, 0.892, 0.835);
    float3 warm_edge  = float3(0.845, 0.805, 0.735);
    float3 col = lerp(warm_light, warm_base, smoothstep(0.0, 0.72, rad));
    col = lerp(col, warm_edge, smoothstep(0.55, 1.35, rad));

    /* Subtle architectural dot grid */
    float step_sz = 28.0;
    float2 cell = (frac(px / step_sz) - 0.5) * step_sz;
    float ddot = length(cell) - 1.15;
    float dot_a = 1.0 - smoothstep(-0.4, 0.6, ddot);
    col = lerp(col, float3(0.73, 0.69, 0.61), dot_a * 0.42);

    /* Subtle drafting crosshairs every 5 cells */
    float big = step_sz * 5.0;
    float2 bc = (frac(px / big) - 0.5) * big;
    float cross_x = (1.0 - smoothstep(0.0, 0.8, abs(bc.y))) * (1.0 - smoothstep(2.5, 3.8, abs(bc.x)));
    float cross_y = (1.0 - smoothstep(0.0, 0.8, abs(bc.x))) * (1.0 - smoothstep(2.5, 3.8, abs(bc.y)));
    float cross_a = max(cross_x, cross_y);
    col = lerp(col, float3(0.66, 0.61, 0.53), cross_a * 0.35);

    /* Subtle sunbeam diagonal wash */
    float beam = exp(-pow((i.uv.x * 0.6 + i.uv.y * 0.45 - 0.25) * 2.2, 2.0));
    col += float3(0.028, 0.022, 0.010) * beam;

    /* Subtle animated paper grain (static in screen space) */
    float grain = (hash21(floor(px)) - 0.5) * 0.022;
    col += grain;

    return float4(saturate(col), 1.0);
}

/* ========================================================================== */
/* Unified instanced SDF primitive + crisp 5x7 glyph pass                     */
/* ========================================================================== */
struct UiOut
{
    float4 pos   : SV_Position;
    float2 local : TEXCOORD0;
    nointerpolation uint id : INSTANCE0;
};

[shader("vertex")]
UiOut ui_vs(uint vid : SV_VertexID, uint iid : SV_InstanceID)
{
    static const float2 kCorners[6] = {
        float2(-1.0, -1.0), float2( 1.0, -1.0), float2( 1.0,  1.0),
        float2(-1.0, -1.0), float2( 1.0,  1.0), float2(-1.0,  1.0),
    };
    Inst inst = push.instances[iid];
    float pad = max(2.0, inst.params.z + 2.0);
    float2 half_ext = inst.rect.zw + pad;
    float2 corner = kCorners[vid];
    float2 local = corner * half_ext;
    float2 px = inst.rect.xy + local;

    UiOut o;
    o.pos   = float4(px_to_clip(px), 0.5, 1.0);
    o.local = local;
    o.id    = iid;
    return o;
}

[shader("fragment")]
float4 ui_fs(UiOut i) : SV_Target0
{
    Inst inst = push.instances[i.id];
    float2 p = i.local;
    float2 b = inst.rect.zw;
    float kind = inst.params.w;

    if (kind < 0.5) {
        /* SHAPE_RECT: rounded box with optional border */
        float r = min(inst.params.x, min(b.x, b.y));
        float bw = inst.params.y;
        float d = sd_round_box(p, b, r);
        float cov = 1.0 - smoothstep(-0.7, 0.7, d);
        if (cov <= 0.002) discard;
        float3 col = inst.color.rgb;
        float a = inst.color.a * cov;
        if (bw > 0.01) {
            float inner = sd_round_box(p, max(b - bw, 0.5), max(r - bw, 0.0));
            float rim = smoothstep(-0.7, 0.7, inner);
            col = lerp(col, inst.color2.rgb, rim * inst.color2.a);
        }
        return float4(col, a);
    }
    if (kind < 1.5) {
        /* SHAPE_CIRCLE */
        float rad = min(b.x, b.y);
        float d = length(p * float2(rad / max(b.x, 0.001), rad / max(b.y, 0.001))) - rad;
        float soft = max(0.7, inst.params.z);
        float cov = 1.0 - smoothstep(-soft, soft, d);
        if (cov <= 0.002) discard;
        float3 col = inst.color.rgb;
        if (inst.params.y > 0.01) {
            float rim = smoothstep(-0.7, 0.7, d + inst.params.y);
            col = lerp(col, inst.color2.rgb, rim * inst.color2.a);
        }
        return float4(col, inst.color.a * cov);
    }
    if (kind < 2.5) {
        /* SHAPE_DIAMOND */
        float d = sd_diamond(p, b);
        float cov = 1.0 - smoothstep(-0.75, 0.75, d);
        if (cov <= 0.002) discard;
        float3 col = inst.color.rgb;
        if (inst.params.y > 0.01) {
            float rim = smoothstep(-0.75, 0.75, d + inst.params.y);
            col = lerp(col, inst.color2.rgb, rim * inst.color2.a);
        }
        return float4(col, inst.color.a * cov);
    }
    if (kind < 3.5) {
        /* SHAPE_CHEVRON: directional arrow rotated by params.x */
        float ang = inst.params.x;
        float cs = cos(ang), sn = sin(ang);
        float2 q = float2(p.x * cs + p.y * sn, -p.x * sn + p.y * cs) / max(min(b.x, b.y), 0.001);
        float d1 = sd_round_box(float2(q.x * 0.75 + q.y * 0.75 + 0.14, q.x * 0.75 - q.y * 0.75 + 0.14), float2(0.45, 0.16), 0.06);
        float d2 = sd_round_box(float2(q.x * 0.75 - q.y * 0.75 + 0.14, q.x * 0.75 + q.y * 0.75 + 0.14), float2(0.45, 0.16), 0.06);
        /* simpler clean chevron arms */
        float2 a1 = q - float2(0.18, 0.0);
        float e1 = abs(a1.x + abs(a1.y) * 0.85) - 0.18;
        float e2 = max(abs(a1.y) - 0.62, a1.x - 0.18);
        float d = max(e1, e2);
        d = min(d, max(d1, d2) + 10.0);
        float cov = 1.0 - smoothstep(-0.06, 0.06, d);
        if (cov <= 0.002) discard;
        return float4(inst.color.rgb, inst.color.a * cov);
    }
    if (kind < 4.5) {
        /* SHAPE_GLYPH: 5x7 crisp rounded-pixel bitmap font packed in uint4 glyph */
        float2 uv = (p + b) / max(b * 2.0, float2(1.0, 1.0));
        if (uv.x < 0.0 || uv.x >= 1.0 || uv.y < 0.0 || uv.y >= 1.0) discard;
        float fx = uv.x * 5.0;
        float fy = uv.y * 7.0;
        int col_i = clamp((int)floor(fx), 0, 4);
        int row_i = clamp((int)floor(fy), 0, 6);
        uint bit_idx = (uint)(row_i * 5 + col_i);
        uint bit = (bit_idx < 30u)
            ? ((inst.glyph.x >> bit_idx) & 1u)
            : ((inst.glyph.y >> (bit_idx - 30u)) & 1u);
        if (bit == 0u) discard;
        float2 cell = frac(float2(fx, fy)) - 0.5;
        float d = sd_round_box(cell, float2(0.50, 0.50), 0.08);
        float cov = 1.0 - smoothstep(-0.08, 0.06, d);
        if (cov <= 0.002) discard;
        return float4(inst.color.rgb, inst.color.a * cov);
    }
    if (kind < 5.5) {
        /* SHAPE_RING: hollow circle */
        float rad = min(b.x, b.y);
        float thick = max(1.0, inst.params.y);
        float d = abs(length(p) - (rad - thick * 0.5)) - thick * 0.5;
        float cov = 1.0 - smoothstep(-0.75, 0.75, d);
        if (cov <= 0.002) discard;
        return float4(inst.color.rgb, inst.color.a * cov);
    }
    if (kind < 6.5) {
        /* SHAPE_DASH_H: animated dashed circuit line */
        float period = max(6.0, inst.params.x);
        float phase = inst.params.y;
        float s = frac((p.x + b.x + phase) / period);
        float dash = step(s, 0.55);
        float d = sd_round_box(p, b, min(b.x, b.y));
        float cov = (1.0 - smoothstep(-0.6, 0.6, d)) * dash;
        if (cov <= 0.002) discard;
        return float4(inst.color.rgb, inst.color.a * cov);
    }
    if (kind < 7.5) {
        /* SHAPE_SHADOW: soft rounded contact shadow */
        float r = min(inst.params.x, min(b.x, b.y));
        float blur = max(2.0, inst.params.z);
        float d = sd_round_box(p, b - blur * 0.25, r);
        float cov = 1.0 - smoothstep(-blur * 0.35, blur, d);
        cov = cov * cov;
        if (cov <= 0.002) discard;
        return float4(inst.color.rgb, inst.color.a * cov);
    }

    /* SHAPE_SPIKE: crisp 4-point forged hazard star */
    float2 q = abs(p) / max(b, 0.001);
    float d_diag = (q.x + q.y) - 0.92;
    float d_cross = min(max(q.x * 2.2 + q.y * 0.55 - 1.05, 0.0), max(q.y * 2.2 + q.x * 0.55 - 1.05, 0.0));
    float d = min(d_diag, d_cross - 0.02);
    float cov = 1.0 - smoothstep(-0.04, 0.04, d);
    if (cov <= 0.002) discard;
    float rim = smoothstep(-0.11, -0.01, d);
    float3 col = lerp(inst.color.rgb, inst.color2.rgb, rim * inst.color2.a * 0.40);
    return float4(col, inst.color.a * cov);
}
