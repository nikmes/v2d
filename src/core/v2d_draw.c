#include "v2d_draw.h"
#include "v2d.h"
#include "raylib.h"

#include <stdarg.h>

/* Core modules log through the platform TraceLog when it exists (weak on the host). */
extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));

static V2dBatch *s_batch;
static uint8_t s_blend = V2D_BLEND_ALPHA;
static int s_blend_warned;

void v2d__draw_set_blend(uint8_t blend)
{
    if (blend >= V2D_BLEND_COUNT) blend = V2D_BLEND_ALPHA;
    s_blend = blend;
}

uint8_t v2d__draw_blend(void)
{
    return s_blend;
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
    s_blend = blend;
}

void EndBlendMode(void)
{
    s_blend = V2D_BLEND_ALPHA;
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
    v2d_batch_set_state(b, V2D_PROG_SOLID, s_blend);
    v2d_batch_add_quad(b, x, y, w, h, rgba);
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
