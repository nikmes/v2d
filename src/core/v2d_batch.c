#include "v2d_batch.h"

#include <string.h>

_Static_assert(sizeof(V2dDrawCmd) == V2D_DRAWCMD_SIZE, "V2dDrawCmd must be 32 bytes");

void v2d_batch_init(V2dBatch *b, void *vertex_mem, uint32_t vertex_bytes,
                    void *cmd_mem, uint32_t cmd_bytes, int width, int height)
{
    memset(b, 0, sizeof(*b));
    v2d_ring_init(&b->vertex_ring, vertex_mem, vertex_bytes);
    v2d_ring_init(&b->cmd_ring, cmd_mem, cmd_bytes);
    b->width = width;
    b->height = height;
    b->program = V2D_PROG_SOLID;
    b->blend = V2D_BLEND_NORMAL;
}

void v2d_batch_reset(V2dBatch *b)
{
    v2d_ring_reset(&b->vertex_ring);
    v2d_ring_reset(&b->cmd_ring);
    b->program = V2D_PROG_SOLID;
    b->blend = V2D_BLEND_NORMAL;
    b->run_open = 0;
    b->run_first_vertex = 0;
    b->run_quads = 0;
    b->error = 0;
}

static void batch_close_run(V2dBatch *b)
{
    if (!b->run_open || b->run_quads == 0) {
        b->run_open = 0;
        b->run_quads = 0;
        return;
    }

    V2dDrawCmd *cmd = (V2dDrawCmd *)v2d_ring_alloc(&b->cmd_ring, sizeof(V2dDrawCmd), 4);
    if (!cmd) {
        b->error = 1;
        b->run_open = 0;
        b->run_quads = 0;
        return;
    }
    memset(cmd, 0, sizeof(*cmd));
    cmd->kind = V2D_CMD_RUN;
    cmd->program = b->program;
    cmd->blend = b->blend;
    cmd->first_vertex = b->run_first_vertex;
    cmd->vertex_count = b->run_quads * 4u;
    cmd->quad_count = b->run_quads;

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
    if (b->run_open && b->program == program && b->blend == blend) return;
    batch_close_run(b);
    if (b->error) return;
    b->program = program;
    b->blend = blend;
}

int v2d_batch_add_quad(V2dBatch *b, float x, float y, float w, float h, uint32_t rgba)
{
    if (b->error) return -1;
    if (b->run_open && b->run_quads >= V2D_BATCH_MAX_QUADS) {
        batch_close_run(b);
        if (b->error) return -1;
    }

    uint32_t first_vertex = v2d_ring_used(&b->vertex_ring) / V2D_VERTEX_STRIDE;
    V2dVertex *v = (V2dVertex *)v2d_ring_alloc(&b->vertex_ring, 4u * V2D_VERTEX_STRIDE, 4);
    if (!v) {
        b->error = 1;
        return -1;
    }

    uint8_t r = (uint8_t)((rgba >> 24) & 0xFFu);
    uint8_t g = (uint8_t)((rgba >> 16) & 0xFFu);
    uint8_t bl = (uint8_t)((rgba >> 8) & 0xFFu);
    uint8_t a = (uint8_t)(rgba & 0xFFu);

    v2d_vertex_set(&v[0], x, y, 0.0f, 0.0f, r, g, bl, a);
    v2d_vertex_set(&v[1], x + w, y, 1.0f, 0.0f, r, g, bl, a);
    v2d_vertex_set(&v[2], x, y + h, 0.0f, 1.0f, r, g, bl, a);
    v2d_vertex_set(&v[3], x + w, y + h, 1.0f, 1.0f, r, g, bl, a);

    if (!b->run_open) {
        b->run_open = 1;
        b->run_first_vertex = first_vertex;
        b->run_quads = 0;
    }
    b->run_quads++;
    return 0;
}

void v2d_batch_clear(V2dBatch *b, float r, float g, float b_comp, float a)
{
    if (b->error) return;
    batch_close_run(b);
    if (b->error) return;

    V2dDrawCmd *cmd = (V2dDrawCmd *)v2d_ring_alloc(&b->cmd_ring, sizeof(V2dDrawCmd), 4);
    if (!cmd) {
        b->error = 1;
        return;
    }
    memset(cmd, 0, sizeof(*cmd));
    cmd->kind = V2D_CMD_CLEAR;
    cmd->program = V2D_PROG_CLEAR;
    cmd->blend = V2D_BLEND_NONE;
    cmd->clear_color[0] = r;
    cmd->clear_color[1] = g;
    cmd->clear_color[2] = b_comp;
    cmd->clear_color[3] = a;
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
