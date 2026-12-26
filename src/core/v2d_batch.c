#include "v2d_batch.h"
#include "v2d_shader.h"

#include <math.h>
#include <string.h>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

_Static_assert(sizeof(V2dDrawCmd) == V2D_DRAWCMD_SIZE, "V2dDrawCmd must be 32 bytes");

typedef uint32_t v2d_u32_alias __attribute__((__may_alias__));

_Static_assert(sizeof(V2dVertex) == V2D_VERTEX_STRIDE, "vertex size");

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));
static int s_uniform_overflow_warned;

static inline uint32_t batch_xy_word(float x, float y)
{
    int16_t ix = v2d_s16_subpixel(x);
    int16_t iy = v2d_s16_subpixel(y);
    return (uint32_t)(uint16_t)ix | ((uint32_t)(uint16_t)iy << 16);
}

static inline void batch_store_vertex(V2dVertex *dst, uint32_t xy, uint32_t uv, uint32_t color)
{
    v2d_u32_alias *p = (v2d_u32_alias *)(void *)dst;
    p[0] = xy;
    p[1] = uv;
    p[2] = color;
}

uint32_t v2d_batch_color_word(uint32_t rgba)
{
    unsigned int a = rgba & 0xFFu;
    unsigned int r = (rgba >> 24) & 0xFFu;
    unsigned int g = (rgba >> 16) & 0xFFu;
    unsigned int b = (rgba >> 8) & 0xFFu;
    if (a == 0u) {
        r = g = b = 0u;
    } else if (a != 255u) {
        r = v2d_premultiply((uint8_t)r, (uint8_t)a);
        g = v2d_premultiply((uint8_t)g, (uint8_t)a);
        b = v2d_premultiply((uint8_t)b, (uint8_t)a);
    }
    return r | (g << 8) | (b << 16) | (a << 24);
}

static int program_uses_texture(uint8_t program)
{
    return program == V2D_PROG_RGBA || program == V2D_PROG_MASK ||
           program == V2D_PROG_EFFECT || program == V2D_PROG_TRANSITION ||
           program == V2D_PROG_GRADE || program == V2D_PROG_CUSTOM;
}

void v2d_batch_init(V2dBatch *b, void *vertex_mem, uint32_t vertex_bytes,
                    void *cmd_mem, uint32_t cmd_bytes, int width, int height)
{
    memset(b, 0, sizeof(*b));
    v2d_ring_init(&b->vertex_ring, vertex_mem, vertex_bytes);
    v2d_ring_init(&b->cmd_ring, cmd_mem, cmd_bytes);
    v2d_ring_init(&b->uniform_ring, NULL, 0);
    b->width = width;
    b->height = height;
    b->program = V2D_PROG_SOLID;
    b->blend = V2D_BLEND_ALPHA;
    b->texture = 0u;
    b->texture2 = 0u;
    b->effect = 0u;
    b->effect_strength = 0.0f;
    b->effect_time = 0.0f;
    b->transition = 0u;
    b->transition_progress = 0.0f;
    b->transition_time = 0.0f;
    b->grade_brightness = 0.0f;
    b->grade_contrast = 0.0f;
    b->grade_saturation = 0.0f;
    b->cam_c = 1.0f;
    b->cam_s = 0.0f;
}

void v2d_batch_new_scene(V2dBatch *b, int width, int height)
{
    if (!b) return;
    b->width = width;
    b->height = height;
    b->program = V2D_PROG_SOLID;
    b->blend = V2D_BLEND_ALPHA;
    b->texture = 0u;
    b->texture2 = 0u;
    b->effect = 0u;
    b->effect_strength = 0.0f;
    b->effect_time = 0.0f;
    b->transition = 0u;
    b->transition_progress = 0.0f;
    b->transition_time = 0.0f;
    b->grade_brightness = 0.0f;
    b->grade_contrast = 0.0f;
    b->grade_saturation = 0.0f;
    b->custom_slot = 0;
    b->run_open = 0;
    b->run_first_vertex = 0;
    b->run_quads = 0;
    memset(&b->camera, 0, sizeof(b->camera));
    b->cam_c = 1.0f;
    b->cam_s = 0.0f;
    b->scissor_active = 0;
    b->scissor_x = b->scissor_y = b->scissor_w = b->scissor_h = 0;
}

void v2d_batch_reset(V2dBatch *b)
{
    v2d_ring_reset(&b->vertex_ring);
    v2d_ring_reset(&b->cmd_ring);
    v2d_ring_reset(&b->uniform_ring);
    b->program = V2D_PROG_SOLID;
    b->blend = V2D_BLEND_ALPHA;
    b->texture = 0u;
    b->texture2 = 0u;
    b->effect = 0u;
    b->effect_strength = 0.0f;
    b->effect_time = 0.0f;
    b->transition = 0u;
    b->transition_progress = 0.0f;
    b->transition_time = 0.0f;
    b->grade_brightness = 0.0f;
    b->grade_contrast = 0.0f;
    b->grade_saturation = 0.0f;
    b->custom_slot = 0;
    b->run_open = 0;
    b->run_first_vertex = 0;
    b->run_quads = 0;
    b->error = 0;
    memset(&b->camera, 0, sizeof(b->camera));
    b->cam_c = 1.0f;
    b->cam_s = 0.0f;
    b->scissor_active = 0;
    b->scissor_x = b->scissor_y = b->scissor_w = b->scissor_h = 0;
}

static V2dDrawCmd *batch_append_cmd(V2dBatch *b)
{
    V2dDrawCmd *cmd = (V2dDrawCmd *)v2d_ring_alloc(&b->cmd_ring, sizeof(V2dDrawCmd), 4);
    if (!cmd) {
        b->error = 1;
        return NULL;
    }
    memset(cmd, 0, sizeof(*cmd));
    return cmd;
}

static void batch_close_run(V2dBatch *b)
{
    if (!b->run_open || b->run_quads == 0) {
        b->run_open = 0;
        b->run_quads = 0;
        return;
    }

    uint32_t custom_offset = 0u;
    uint32_t custom_count = 0u;
    if (b->program == V2D_PROG_CUSTOM) {
        int slot = (int)b->custom_slot;
        int nfloats = v2d__shader_uniform_pack_size(slot);
        if (nfloats > 0) {
            uint32_t bytes = (uint32_t)nfloats * (uint32_t)sizeof(float);
            uint32_t before = b->uniform_ring.used;
            float *dst = (float *)v2d_ring_alloc(&b->uniform_ring, bytes, 4u);
            if (!dst || v2d__shader_pack_uniforms(slot, dst, nfloats) != nfloats) {
                if (!s_uniform_overflow_warned) {
                    s_uniform_overflow_warned = 1;
                    if (TraceLog) {
                        TraceLog(LOG_WARNING, "SHADER: uniform ring full, custom draw skipped");
                    }
                }
                b->run_open = 0;
                b->run_first_vertex = 0;
                b->run_quads = 0;
                return;
            }
            custom_offset = before / (uint32_t)sizeof(float);
            custom_count = (uint32_t)nfloats;
        }
    }

    V2dDrawCmd *cmd = batch_append_cmd(b);
    if (!cmd) {
        b->run_open = 0;
        b->run_quads = 0;
        return;
    }
    cmd->kind = V2D_CMD_RUN;
    cmd->program = b->program;
    cmd->blend = b->blend;
    cmd->first_vertex = b->run_first_vertex;
    cmd->vertex_count = b->run_quads * 4u;
    cmd->quad_count = b->run_quads;
    cmd->u.run.texture = program_uses_texture(b->program) ? b->texture : 0u;
    if (b->program == V2D_PROG_EFFECT) {
        cmd->u.run.effect = b->effect;
        cmd->u.run.strength = b->effect_strength;
        cmd->u.run.time = b->effect_time;
    } else if (b->program == V2D_PROG_TRANSITION) {
        cmd->reserved = (uint8_t)b->transition;
        cmd->u.trans.texture = b->texture;
        cmd->u.trans.texture2 = b->texture2;
        cmd->u.trans.progress = b->transition_progress;
        cmd->u.trans.time = b->transition_time;
    } else if (b->program == V2D_PROG_GRADE) {
        cmd->u.grade.texture = b->texture;
        cmd->u.grade.brightness = b->grade_brightness;
        cmd->u.grade.contrast = b->grade_contrast;
        cmd->u.grade.saturation = b->grade_saturation;
    } else if (b->program == V2D_PROG_CUSTOM) {
        cmd->reserved = b->custom_slot;
        cmd->u.custom.texture = b->texture;
        cmd->u.custom.texture2 = b->texture2;
        cmd->u.custom.uniform_offset = custom_offset;
        cmd->u.custom.uniform_count = custom_count;
    }

    b->run_open = 0;
    b->run_first_vertex = 0;
    b->run_quads = 0;
}

void v2d_batch_flush(V2dBatch *b)
{
    batch_close_run(b);
}

void v2d_batch_set_state(V2dBatch *b, uint8_t program, uint8_t blend)
{
    if (b->error) return;
    uint32_t texture = program_uses_texture(program) ? b->texture : 0u;
    uint32_t texture2 = (program == V2D_PROG_TRANSITION || program == V2D_PROG_CUSTOM)
                            ? b->texture2
                            : 0u;
    if (b->run_open && b->program == program && b->blend == blend) return;
    batch_close_run(b);
    if (b->error) return;
    b->program = program;
    b->blend = blend;
    b->texture = texture;
    b->texture2 = texture2;
    if (program != V2D_PROG_EFFECT) {
        b->effect = 0u;
        b->effect_strength = 0.0f;
        b->effect_time = 0.0f;
    }
    if (program != V2D_PROG_TRANSITION) {
        b->transition = 0u;
        b->transition_progress = 0.0f;
        b->transition_time = 0.0f;
    }
    if (program != V2D_PROG_GRADE) {
        b->grade_brightness = 0.0f;
        b->grade_contrast = 0.0f;
        b->grade_saturation = 0.0f;
    }
    if (program != V2D_PROG_CUSTOM) b->custom_slot = 0;
}

void v2d_batch_set_texture(V2dBatch *b, uint32_t texture)
{
    if (!b || b->error) return;
    if (b->texture == texture) return;
    batch_close_run(b);
    if (b->error) return;
    b->texture = texture;
}

void v2d_batch_set_effect(V2dBatch *b, uint32_t effect, float strength, float time)
{
    if (!b || b->error) return;
    if (b->effect == effect && b->effect_strength == strength && b->effect_time == time) return;
    batch_close_run(b);
    if (b->error) return;
    b->effect = effect;
    b->effect_strength = strength;
    b->effect_time = time;
}

void v2d_batch_set_texture2(V2dBatch *b, uint32_t texture2)
{
    if (!b || b->error) return;
    if (b->texture2 == texture2) return;
    batch_close_run(b);
    if (b->error) return;
    b->texture2 = texture2;
}

void v2d_batch_set_transition(V2dBatch *b, uint32_t transition, float progress, float time)
{
    if (!b || b->error) return;
    if (b->transition == transition && b->transition_progress == progress &&
        b->transition_time == time) {
        return;
    }
    batch_close_run(b);
    if (b->error) return;
    b->transition = transition;
    b->transition_progress = progress;
    b->transition_time = time;
}

void v2d_batch_set_grade(V2dBatch *b, float brightness, float contrast, float saturation)
{
    if (!b || b->error) return;
    if (b->grade_brightness == brightness && b->grade_contrast == contrast &&
        b->grade_saturation == saturation) {
        return;
    }
    batch_close_run(b);
    if (b->error) return;
    b->grade_brightness = brightness;
    b->grade_contrast = contrast;
    b->grade_saturation = saturation;
}

void v2d_batch_set_custom(V2dBatch *b, uint8_t slot, uint32_t texture, uint32_t texture2)
{
    if (!b || b->error) return;
    if (b->program == V2D_PROG_CUSTOM && b->custom_slot == slot &&
        b->texture == texture && b->texture2 == texture2) {
        return;
    }
    batch_close_run(b);
    if (b->error) return;
    b->custom_slot = slot;
    b->texture = texture;
    b->texture2 = texture2;
}

void v2d_batch_set_uniform_ring(V2dBatch *b, void *mem, uint32_t bytes)
{
    if (!b) return;
    v2d_ring_init(&b->uniform_ring, mem, bytes);
}

static inline __attribute__((always_inline)) V2dVertex *batch_begin_quad(V2dBatch *b,
                                                                          uint32_t *first_vertex)
{
    if (!b || b->error) return NULL;
    if (b->run_open && b->run_quads >= V2D_BATCH_MAX_QUADS) {
        batch_close_run(b);
        if (b->error) return NULL;
    }
    uint32_t used = b->vertex_ring.used;
    uint32_t cap = b->vertex_ring.capacity;
    if (!b->vertex_ring.base || used > cap ||
        (cap - used) < 4u * V2D_VERTEX_STRIDE) {
        b->error = 1;
        return NULL;
    }
    *first_vertex = used / V2D_VERTEX_STRIDE;
    b->vertex_ring.used = used + 4u * V2D_VERTEX_STRIDE;
    return (V2dVertex *)(void *)(b->vertex_ring.base + used);
}

static inline __attribute__((always_inline)) void batch_end_quad(V2dBatch *b,
                                                                  uint32_t first_vertex)
{
    if (!b->run_open) {
        b->run_open = 1;
        b->run_first_vertex = first_vertex;
        b->run_quads = 0;
    }
    b->run_quads++;
}

int v2d_batch_add_quad_verts(V2dBatch *b, const V2dBatchVert v[4])
{
    if (!b || !v || b->error) return -1;
    uint32_t first_vertex;
    V2dVertex *out = batch_begin_quad(b, &first_vertex);
    if (!out) return -1;

    int cam_active = b->camera.active;
    float cam_c = b->cam_c;
    float cam_s = b->cam_s;
    int same_color = (v[0].rgba == v[1].rgba) && (v[0].rgba == v[2].rgba) &&
                     (v[0].rgba == v[3].rgba);
    uint8_t cr = 0, cg = 0, cb = 0, ca = 0;
    if (same_color) {
        cr = (uint8_t)((v[0].rgba >> 24) & 0xFFu);
        cg = (uint8_t)((v[0].rgba >> 16) & 0xFFu);
        cb = (uint8_t)((v[0].rgba >> 8) & 0xFFu);
        ca = (uint8_t)(v[0].rgba & 0xFFu);
        if (ca == 255u) {
        } else if (ca == 0u) {
            cr = cg = cb = 0;
        } else {
            cr = v2d_premultiply(cr, ca);
            cg = v2d_premultiply(cg, ca);
            cb = v2d_premultiply(cb, ca);
        }
    }
    _Alignas(16) V2dVertex tmp[4];
    if (!cam_active && same_color) {
        for (unsigned int i = 0; i < 4u; i++) {
            V2dVertex *o = &tmp[i];
            o->x = v2d_s16_subpixel(v[i].x);
            o->y = v2d_s16_subpixel(v[i].y);
            o->u = v2d_f16_from_float(v[i].u);
            o->v = v2d_f16_from_float(v[i].v);
            o->r = cr;
            o->g = cg;
            o->b = cb;
            o->a = ca;
        }
    } else {
        for (unsigned int i = 0; i < 4u; i++) {
            float sx = v[i].x;
            float sy = v[i].y;
            if (cam_active) {
                float dx = (v[i].x - b->camera.target_x) * b->camera.zoom;
                float dy = (v[i].y - b->camera.target_y) * b->camera.zoom;
                sx = dx * cam_c - dy * cam_s + b->camera.offset_x;
                sy = dx * cam_s + dy * cam_c + b->camera.offset_y;
            }
            V2dVertex *o = &tmp[i];
            o->x = v2d_s16_subpixel(sx);
            o->y = v2d_s16_subpixel(sy);
            o->u = v2d_f16_from_float(v[i].u);
            o->v = v2d_f16_from_float(v[i].v);
            if (same_color) {
                o->r = cr;
                o->g = cg;
                o->b = cb;
                o->a = ca;
            } else {
                uint8_t r = (uint8_t)((v[i].rgba >> 24) & 0xFFu);
                uint8_t g = (uint8_t)((v[i].rgba >> 16) & 0xFFu);
                uint8_t bl = (uint8_t)((v[i].rgba >> 8) & 0xFFu);
                uint8_t a = (uint8_t)(v[i].rgba & 0xFFu);
                v2d_vertex_set(o, sx, sy, v[i].u, v[i].v, r, g, bl, a);
            }
        }
    }
#if defined(__ARM_NEON)
    {
        const uint32_t *src = (const uint32_t *)(const void *)tmp;
        uint32_t *dst = (uint32_t *)(void *)out;
        uint32x4_t a0 = vld1q_u32(src);
        uint32x4_t a1 = vld1q_u32(src + 4);
        uint32x4_t a2 = vld1q_u32(src + 8);
        vst1q_u32(dst, a0);
        vst1q_u32(dst + 4, a1);
        vst1q_u32(dst + 8, a2);
    }
#else
    memcpy(out, tmp, sizeof(tmp));
#endif

    batch_end_quad(b, first_vertex);
    return 0;
}

int v2d_batch_add_triangle_verts(V2dBatch *b, const V2dBatchVert v[3])
{
    if (!v) return -1;
    V2dBatchVert quad[4] = { v[0], v[1], v[2], v[2] };
    return v2d_batch_add_quad_verts(b, quad);
}

static inline __attribute__((always_inline)) void batch_emit_quad_prepared(
    V2dBatch *b, float x0, float y0, float x1, float y1, float x2, float y2, float x3,
    float y3, uint32_t uv0, uint32_t uv1, uint32_t uv2, uint32_t uv3, uint32_t color)
{
    uint32_t first_vertex;
    V2dVertex *out = batch_begin_quad(b, &first_vertex);
    if (!out) return;

    if (!b->camera.active) {
        batch_store_vertex(&out[0], batch_xy_word(x0, y0), uv0, color);
        batch_store_vertex(&out[1], batch_xy_word(x1, y1), uv1, color);
        batch_store_vertex(&out[2], batch_xy_word(x2, y2), uv2, color);
        batch_store_vertex(&out[3], batch_xy_word(x3, y3), uv3, color);
    } else {
        float c = b->cam_c;
        float s = b->cam_s;
        float ox = b->camera.offset_x;
        float oy = b->camera.offset_y;
        float tx = b->camera.target_x;
        float ty = b->camera.target_y;
        float z = b->camera.zoom;
        float dx, dy;
        dx = (x0 - tx) * z;
        dy = (y0 - ty) * z;
        batch_store_vertex(&out[0], batch_xy_word(dx * c - dy * s + ox, dx * s + dy * c + oy),
                           uv0, color);
        dx = (x1 - tx) * z;
        dy = (y1 - ty) * z;
        batch_store_vertex(&out[1], batch_xy_word(dx * c - dy * s + ox, dx * s + dy * c + oy),
                           uv1, color);
        dx = (x2 - tx) * z;
        dy = (y2 - ty) * z;
        batch_store_vertex(&out[2], batch_xy_word(dx * c - dy * s + ox, dx * s + dy * c + oy),
                           uv2, color);
        dx = (x3 - tx) * z;
        dy = (y3 - ty) * z;
        batch_store_vertex(&out[3], batch_xy_word(dx * c - dy * s + ox, dx * s + dy * c + oy),
                           uv3, color);
    }
    batch_end_quad(b, first_vertex);
}

static inline __attribute__((always_inline)) void batch_emit_tri_prepared(
    V2dBatch *b, float x0, float y0, float x1, float y1, float x2, float y2, uint32_t color)
{
    uint32_t first_vertex;
    V2dVertex *out = batch_begin_quad(b, &first_vertex);
    if (!out) return;

    uint32_t xy0, xy1, xy2;
    if (!b->camera.active) {
        xy0 = batch_xy_word(x0, y0);
        xy1 = batch_xy_word(x1, y1);
        xy2 = batch_xy_word(x2, y2);
    } else {
        float c = b->cam_c;
        float s = b->cam_s;
        float ox = b->camera.offset_x;
        float oy = b->camera.offset_y;
        float tx = b->camera.target_x;
        float ty = b->camera.target_y;
        float z = b->camera.zoom;
        float dx, dy;
        dx = (x0 - tx) * z;
        dy = (y0 - ty) * z;
        xy0 = batch_xy_word(dx * c - dy * s + ox, dx * s + dy * c + oy);
        dx = (x1 - tx) * z;
        dy = (y1 - ty) * z;
        xy1 = batch_xy_word(dx * c - dy * s + ox, dx * s + dy * c + oy);
        dx = (x2 - tx) * z;
        dy = (y2 - ty) * z;
        xy2 = batch_xy_word(dx * c - dy * s + ox, dx * s + dy * c + oy);
    }
    batch_store_vertex(&out[0], xy0, 0u, color);
    batch_store_vertex(&out[1], xy1, 0u, color);
    batch_store_vertex(&out[2], xy2, 0u, color);
    batch_store_vertex(&out[3], xy2, 0u, color);
    batch_end_quad(b, first_vertex);
}

int v2d_batch_add_quad_fast(V2dBatch *b, float x0, float y0, float x1, float y1,
                            float x2, float y2, float x3, float y3,
                            float u0, float v0, float u1, float v1, uint32_t rgba)
{
    if (!b || b->error) return -1;
    uint32_t color = v2d_batch_color_word(rgba);
    uint32_t uv0, uv1, uv2, uv3;
    if (u0 == 0.0f && v0 == 0.0f && u1 == 0.0f && v1 == 0.0f) {
        uv0 = uv1 = uv2 = uv3 = 0u;
    } else if (u0 == 0.0f && v0 == 0.0f && u1 == 1.0f && v1 == 1.0f) {
        uv0 = 0u;
        uv1 = 0x00003C00u;
        uv2 = 0x3C000000u;
        uv3 = 0x3C003C00u;
    } else {
        uint16_t fu0 = v2d_f16_from_float(u0);
        uint16_t fv0 = v2d_f16_from_float(v0);
        uint16_t fu1 = v2d_f16_from_float(u1);
        uint16_t fv1 = v2d_f16_from_float(v1);
        uv0 = (uint32_t)fu0 | ((uint32_t)fv0 << 16);
        uv1 = (uint32_t)fu1 | ((uint32_t)fv0 << 16);
        uv2 = (uint32_t)fu0 | ((uint32_t)fv1 << 16);
        uv3 = (uint32_t)fu1 | ((uint32_t)fv1 << 16);
    }
    batch_emit_quad_prepared(b, x0, y0, x1, y1, x2, y2, x3, y3, uv0, uv1, uv2, uv3, color);
    return b->error ? -1 : 0;
}

int v2d_batch_add_tri_color(V2dBatch *b, float x0, float y0, float x1, float y1,
                            float x2, float y2, uint32_t color)
{
    if (!b || b->error) return -1;
    batch_emit_tri_prepared(b, x0, y0, x1, y1, x2, y2, color);
    return b->error ? -1 : 0;
}

int v2d_batch_add_tri_solid(V2dBatch *b, float x0, float y0, float x1, float y1,
                            float x2, float y2, uint32_t rgba)
{
    if (!b || b->error) return -1;
    return v2d_batch_add_tri_color(b, x0, y0, x1, y1, x2, y2, v2d_batch_color_word(rgba));
}

int v2d_batch_add_quad(V2dBatch *b, float x, float y, float w, float h, uint32_t rgba)
{
    return v2d_batch_add_quad_fast(b, x, y, x + w, y, x, y + h, x + w, y + h,
                                   0.0f, 0.0f, 1.0f, 1.0f, rgba);
}

static int batch_append_raw_quad(V2dBatch *b, float x, float y, float w, float h)
{
    V2dVertex *out = (V2dVertex *)v2d_ring_alloc(&b->vertex_ring, 4u * V2D_VERTEX_STRIDE, 16);
    if (!out) {
        b->error = 1;
        return -1;
    }
    v2d_vertex_set(&out[0], x, y, 0.0f, 0.0f, 0, 0, 0, 0);
    v2d_vertex_set(&out[1], x + w, y, 1.0f, 0.0f, 0, 0, 0, 0);
    v2d_vertex_set(&out[2], x, y + h, 0.0f, 1.0f, 0, 0, 0, 0);
    v2d_vertex_set(&out[3], x + w, y + h, 1.0f, 1.0f, 0, 0, 0, 0);
    return 0;
}

void v2d_batch_set_camera(V2dBatch *b, float offset_x, float offset_y,
                          float target_x, float target_y, float rotation_deg, float zoom)
{
    if (!b) return;
    b->camera.offset_x = offset_x;
    b->camera.offset_y = offset_y;
    b->camera.target_x = target_x;
    b->camera.target_y = target_y;
    b->camera.rotation_deg = rotation_deg;
    b->camera.zoom = zoom;
    b->camera.active = 1;
    float angle = rotation_deg * (3.14159265358979323846f / 180.0f);
    b->cam_c = cosf(angle);
    b->cam_s = sinf(angle);
}

void v2d_batch_clear_camera(V2dBatch *b)
{
    if (!b) return;
    memset(&b->camera, 0, sizeof(b->camera));
    b->cam_c = 1.0f;
    b->cam_s = 0.0f;
}

void v2d_batch_set_scissor(V2dBatch *b, int x, int y, int w, int h)
{
    if (!b || b->error) return;

    int x0 = x;
    int y0 = y;
    int x1 = x + w;
    int y1 = y + h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > b->width) x1 = b->width;
    if (y1 > b->height) y1 = b->height;
    int cw = x1 - x0;
    int ch = y1 - y0;
    if (cw < 0) cw = 0;
    if (ch < 0) ch = 0;

    if (b->scissor_active && b->scissor_x == x0 && b->scissor_y == y0 &&
        b->scissor_w == cw && b->scissor_h == ch) {
        return;
    }

    batch_close_run(b);
    if (b->error) return;
    uint32_t first_vertex = v2d_ring_used(&b->vertex_ring) / V2D_VERTEX_STRIDE;
    if (batch_append_raw_quad(b, 0.0f, 0.0f, (float)b->width, (float)b->height) < 0) return;
    if (batch_append_raw_quad(b, (float)x0, (float)y0, (float)cw, (float)ch) < 0) return;
    V2dDrawCmd *cmd = batch_append_cmd(b);
    if (!cmd) return;
    cmd->kind = V2D_CMD_SCISSOR_SET;
    cmd->first_vertex = first_vertex;
    cmd->vertex_count = 8u;
    cmd->u.scissor[0] = x0;
    cmd->u.scissor[1] = y0;
    cmd->u.scissor[2] = cw;
    cmd->u.scissor[3] = ch;

    b->scissor_active = 1;
    b->scissor_x = x0;
    b->scissor_y = y0;
    b->scissor_w = cw;
    b->scissor_h = ch;
}

void v2d_batch_clear_scissor(V2dBatch *b)
{
    if (!b || b->error || !b->scissor_active) return;
    batch_close_run(b);
    if (b->error) return;
    V2dDrawCmd *cmd = batch_append_cmd(b);
    if (!cmd) return;
    cmd->kind = V2D_CMD_SCISSOR_OFF;
    b->scissor_active = 0;
    b->scissor_x = b->scissor_y = b->scissor_w = b->scissor_h = 0;
}

void v2d_batch_clear(V2dBatch *b, float r, float g, float b_comp, float a)
{
    if (!b || b->error) return;
    batch_close_run(b);
    if (b->error) return;

    V2dDrawCmd *cmd = batch_append_cmd(b);
    if (!cmd) return;
    cmd->kind = V2D_CMD_CLEAR;
    cmd->program = V2D_PROG_CLEAR;
    cmd->blend = V2D_BLEND_NONE;
    cmd->u.clear_color[0] = r;
    cmd->u.clear_color[1] = g;
    cmd->u.clear_color[2] = b_comp;
    cmd->u.clear_color[3] = a;
}

uint32_t v2d_batch_command_count(const V2dBatch *b)
{
    return v2d_ring_used(&b->cmd_ring) / (uint32_t)sizeof(V2dDrawCmd);
}

const V2dDrawCmd *v2d_batch_commands(const V2dBatch *b)
{
    return (const V2dDrawCmd *)b->cmd_ring.base;
}

int v2d_batch_error(const V2dBatch *b)
{
    return b->error;
}

void v2d_batch_build_quad_ib(uint16_t *indices, uint32_t quad_count)
{
    if (!indices) return;
    for (uint32_t i = 0; i < quad_count; i++) {
        uint16_t base = (uint16_t)(i * 4u);
        indices[i * 6u + 0u] = base;
        indices[i * 6u + 1u] = (uint16_t)(base + 1u);
        indices[i * 6u + 2u] = (uint16_t)(base + 2u);
        indices[i * 6u + 3u] = (uint16_t)(base + 1u);
        indices[i * 6u + 4u] = (uint16_t)(base + 3u);
        indices[i * 6u + 5u] = (uint16_t)(base + 2u);
    }
}
