#include "v2d_draw.h"
#include "v2d.h"
#include "raylib.h"

#include <stdarg.h>

/* Core modules log through the platform TraceLog when it exists (weak on the host). */
extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));

static V2dBatch *s_batch;
uint8_t v2d__blend_state = V2D_BLEND_ALPHA;
static int s_blend_warned;

extern int v2d__gfx_texture_is_cube(uint32_t handle) __attribute__((weak));
static int s_effect_cube_warned;
static int s_effect_invalid_warned;
static int s_effect_kind_warned;

void v2d__draw_set_blend(uint8_t blend)
{
    if (blend >= V2D_BLEND_COUNT) blend = V2D_BLEND_ALPHA;
    v2d__blend_state = blend;
}

uint8_t v2d__draw_blend(void)
{
    return v2d__blend_state;
}

void BeginBlendMode(int mode)
{
    uint8_t blend = V2D_BLEND_ALPHA;
    switch (mode) {
    case BLEND_ALPHA:
    case BLEND_ALPHA_PREMULTIPLY:
        blend = V2D_BLEND_ALPHA;
        break;
    case BLEND_ADDITIVE:
        blend = V2D_BLEND_ADDITIVE;
        break;
    case BLEND_MULTIPLIED:
        blend = V2D_BLEND_MULTIPLIED;
        break;
    case BLEND_ADD_COLORS:
        blend = V2D_BLEND_ADD_COLORS;
        break;
    case BLEND_SUBTRACT_COLORS:
        blend = V2D_BLEND_SUBTRACT_COLORS;
        break;
    default:
        if (!s_blend_warned) {
            s_blend_warned = 1;
            if (TraceLog) {
                TraceLog(LOG_WARNING, "BLEND: mode %d unsupported, using BLEND_ALPHA", mode);
            }
        }
        blend = V2D_BLEND_ALPHA;
        break;
    }
    v2d__blend_state = blend;
}

void EndBlendMode(void)
{
    v2d__blend_state = V2D_BLEND_ALPHA;
}

void v2d__draw_set_batch(V2dBatch *batch)
{
    s_batch = batch;
}

V2dBatch *v2d__draw_batch(void)
{
    return s_batch;
}

void v2d_draw_quad(float x, float y, float w, float h, unsigned int rgba)
{
    V2dBatch *b = s_batch;
    if (!b) return;
    v2d_batch_set_state(b, V2D_PROG_SOLID, v2d__blend_state);
    v2d_batch_add_quad(b, x, y, w, h, rgba);
}

void v2d__draw_mask_quad(uint32_t texture, float x, float y, float w, float h, Color tint)
{
    V2dBatch *b = s_batch;
    if (!b || texture == 0u) return;
    v2d_batch_set_state(b, V2D_PROG_MASK, v2d__blend_state);
    v2d_batch_set_texture(b, texture);
    uint32_t rgba = ((uint32_t)tint.r << 24) | ((uint32_t)tint.g << 16) |
                    ((uint32_t)tint.b << 8) | (uint32_t)tint.a;
    v2d_batch_add_quad_fast(b, x, y, x + w, y, x, y + h, x + w, y + h,
                            0.0f, 0.0f, 1.0f, 1.0f, rgba);
}

void v2d_effect_draw(Texture2D texture, Rectangle source, Rectangle dest,
                     V2dEffect effect, const V2dEffectParams *params)
{
    V2dBatch *b = s_batch;
    if (!b) return;

    if (v2d__gfx_texture_is_cube && v2d__gfx_texture_is_cube(texture.id)) {
        if (!s_effect_cube_warned && TraceLog) {
            s_effect_cube_warned = 1;
            TraceLog(LOG_WARNING, "EFFECT: cubemap textures cannot be drawn with v2d_effect_draw");
        }
        return;
    }
    if (texture.id == 0u || texture.width <= 0 || texture.height <= 0) {
        if (!s_effect_invalid_warned && TraceLog) {
            s_effect_invalid_warned = 1;
            TraceLog(LOG_WARNING, "EFFECT: invalid texture skipped");
        }
        return;
    }

    uint32_t kind = (uint32_t)effect;
    if (kind >= (uint32_t)V2D_EFFECT_COUNT) {
        if (!s_effect_kind_warned && TraceLog) {
            s_effect_kind_warned = 1;
            TraceLog(LOG_WARNING, "EFFECT: unknown effect %u, using V2D_EFFECT_NONE",
                     (unsigned int)kind);
        }
        kind = V2D_EFFECT_NONE;
    }
    if (kind == V2D_EFFECT_NONE) {
        DrawTexturePro(texture, source, dest, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        return;
    }

    float strength = params ? params->strength : 1.0f;
    float time = params ? params->time : 0.0f;
    if (!(strength >= 0.0f)) strength = 0.0f;
    if (strength > 1.0f) strength = 1.0f;
    if (!(time == time)) time = 0.0f;

    float width = (float)texture.width;
    float height = (float)texture.height;
    int flipX = 0;
    if (source.width < 0.0f) {
        flipX = 1;
        source.width = -source.width;
    }
    if (source.height < 0.0f) source.y -= source.height;
    if (dest.width < 0.0f) dest.width = -dest.width;
    if (dest.height < 0.0f) dest.height = -dest.height;

    float x = dest.x;
    float y = dest.y;
    float x1 = x + dest.width;
    float y1 = y + dest.height;
    float u0 = source.x / width;
    float v0 = source.y / height;
    float u1 = (source.x + source.width) / width;
    float v1 = (source.y + source.height) / height;
    if (flipX) {
        float tmp = u0;
        u0 = u1;
        u1 = tmp;
    }

    v2d_batch_set_effect(b, kind, strength, time);
    v2d_batch_set_state(b, V2D_PROG_EFFECT, v2d__blend_state);
    v2d_batch_set_texture(b, texture.id);
    v2d_batch_add_quad_fast(b, x, y, x1, y, x, y1, x1, y1, u0, v0, u1, v1, 0xFFFFFFFFu);
}

void v2d_flush(void)
{
    if (s_batch) v2d_batch_flush(s_batch);
}

void BeginScissorMode(int x, int y, int width, int height)
{
    V2dBatch *b = s_batch;
    if (!b) return;
    v2d_batch_set_scissor(b, x, y, width, height);
}

void EndScissorMode(void)
{
    V2dBatch *b = s_batch;
    if (!b) return;
    v2d_batch_clear_scissor(b);
}
