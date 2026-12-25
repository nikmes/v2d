#include "v2d_batch.h"

#include <math.h>
#include <string.h>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

_Static_assert(sizeof(V2dDrawCmd) == V2D_DRAWCMD_SIZE, "V2dDrawCmd must be 32 bytes");

static int program_uses_texture(uint8_t program)
{
    return program == V2D_PROG_RGBA || program == V2D_PROG_MASK;
}

void v2d_batch_init(V2dBatch *b, void *vertex_mem, uint32_t vertex_bytes,
                    void *cmd_mem, uint32_t cmd_bytes, int width, int height)
{
    memset(b, 0, sizeof(*b));
    v2d_ring_init(&b->vertex_ring, vertex_mem, vertex_bytes);
    v2d_ring_init(&b->cmd_ring, cmd_mem, cmd_bytes);
    b->width = width;
    b->height = height;
    b->program = V2D_PROG_SOLID;
    b->blend = V2D_BLEND_ALPHA;
    b->texture = 0u;
}

void v2d_batch_new_scene(V2dBatch *b, int width, int height)
{
    if (!b) return;
    b->width = width;
    b->height = height;
    b->program = V2D_PROG_SOLID;
    b->blend = V2D_BLEND_ALPHA;
    b->texture = 0u;
    b->run_open = 0;
    b->run_first_vertex = 0;
    b->run_quads = 0;
    memset(&b->camera, 0, sizeof(b->camera));
    b->scissor_active = 0;
    b->scissor_x = b->scissor_y = b->scissor_w = b->scissor_h = 0;
}

void v2d_batch_reset(V2dBatch *b)
{
    v2d_ring_reset(&b->vertex_ring);
    v2d_ring_reset(&b->cmd_ring);
    b->program = V2D_PROG_SOLID;
    b->blend = V2D_BLEND_ALPHA;
    b->texture = 0u;
    b->run_open = 0;
    b->run_first_vertex = 0;
    b->run_quads = 0;
    b->error = 0;
    memset(&b->camera, 0, sizeof(b->camera));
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
    if (b->run_open && b->program == program && b->blend == blend) return;
    batch_close_run(b);
    if (b->error) return;
    b->program = program;
    b->blend = blend;
    b->texture = texture;
}

void v2d_batch_set_texture(V2dBatch *b, uint32_t texture)
{
    if (!b || b->error) return;
    if (b->texture == texture) return;
    batch_close_run(b);
    if (b->error) return;
    b->texture = texture;
}

int v2d_batch_add_quad_verts(V2dBatch *b, const V2dBatchVert v[4])
{
    if (!b || !v || b->error) return -1;
    if (b->run_open && b->run_quads >= V2D_BATCH_MAX_QUADS) {
        batch_close_run(b);
        if (b->error) return -1;
    }

    uint32_t first_vertex = v2d_ring_used(&b->vertex_ring) / V2D_VERTEX_STRIDE;
    V2dVertex *out = (V2dVertex *)v2d_ring_alloc(&b->vertex_ring, 4u * V2D_VERTEX_STRIDE, 16);
    if (!out) {
        b->error = 1;
        return -1;
    }

    int cam_active = b->camera.active;
    float cam_c = 1.0f, cam_s = 0.0f;
    if (cam_active) {
        float angle = b->camera.rotation_deg * (3.14159265358979323846f / 180.0f);
        cam_c = cosf(angle);
        cam_s = sinf(angle);
    }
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

    if (!b->run_open) {
        b->run_open = 1;
        b->run_first_vertex = first_vertex;
        b->run_quads = 0;
    }
    b->run_quads++;
    return 0;
}

int v2d_batch_add_triangle_verts(V2dBatch *b, const V2dBatchVert v[3])
{
    if (!v) return -1;
    V2dBatchVert quad[4] = { v[0], v[1], v[2], v[2] };
    return v2d_batch_add_quad_verts(b, quad);
}

int v2d_batch_add_quad(V2dBatch *b, float x, float y, float w, float h, uint32_t rgba)
{
    V2dBatchVert v[4] = {
        { x, y, 0.0f, 0.0f, rgba },
        { x + w, y, 1.0f, 0.0f, rgba },
        { x, y + h, 0.0f, 1.0f, rgba },
        { x + w, y + h, 1.0f, 1.0f, rgba },
    };
    return v2d_batch_add_quad_verts(b, v);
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
}

void v2d_batch_clear_camera(V2dBatch *b)
{
    if (!b) return;
    memset(&b->camera, 0, sizeof(b->camera));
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
