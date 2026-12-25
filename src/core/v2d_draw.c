#include "v2d_draw.h"
#include "v2d.h"
#include "raylib.h"

static V2dBatch *s_batch;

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
    v2d_batch_set_state(b, V2D_PROG_SOLID, V2D_BLEND_NORMAL);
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
