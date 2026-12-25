#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raylib.h"
#include "v2d_batch.h"
#include "v2d_draw.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static uint8_t g_vmem[64 * 1024];
static uint8_t g_cmem[8 * 1024];
static V2dBatch g_batch;

static void setup(void)
{
    v2d_batch_init(&g_batch, g_vmem, sizeof(g_vmem), g_cmem, sizeof(g_cmem), 960, 544);
    v2d__draw_set_batch(&g_batch);
    v2d__draw_set_blend(V2D_BLEND_ALPHA);
}

static const V2dDrawCmd *flush_cmds(uint32_t *count)
{
    v2d_batch_flush(&g_batch);
    *count = v2d_batch_command_count(&g_batch);
    return v2d_batch_commands(&g_batch);
}

static void expect_mode(int mode, int expected)
{
    BeginBlendMode(mode);
    CHECK(v2d__draw_blend() == (uint8_t)expected);
    EndBlendMode();
    CHECK(v2d__draw_blend() == V2D_BLEND_ALPHA);
}

int main(void)
{
    expect_mode(BLEND_ALPHA, V2D_BLEND_ALPHA);
    expect_mode(BLEND_ADDITIVE, V2D_BLEND_ADDITIVE);
    expect_mode(BLEND_MULTIPLIED, V2D_BLEND_MULTIPLIED);
    expect_mode(BLEND_ADD_COLORS, V2D_BLEND_ADD_COLORS);
    expect_mode(BLEND_SUBTRACT_COLORS, V2D_BLEND_SUBTRACT_COLORS);
    expect_mode(BLEND_ALPHA_PREMULTIPLY, V2D_BLEND_ALPHA);
    expect_mode(BLEND_CUSTOM, V2D_BLEND_ALPHA);
    expect_mode(BLEND_CUSTOM_SEPARATE, V2D_BLEND_ALPHA);
    expect_mode(99, V2D_BLEND_ALPHA);

    /* Shapes use the active blend and split runs when the mode changes. */
    setup();
    DrawRectangle(0, 0, 10, 10, RED);
    BeginBlendMode(BLEND_ADDITIVE);
    DrawRectangle(0, 0, 10, 10, RED);
    DrawRectangle(0, 10, 10, 10, RED);
    BeginBlendMode(BLEND_MULTIPLIED);
    DrawRectangle(0, 20, 10, 10, RED);
    EndBlendMode();
    DrawRectangle(0, 30, 10, 10, RED);
    uint32_t n = 0;
    const V2dDrawCmd *c = flush_cmds(&n);
    CHECK(n == 4u);
    CHECK(c[0].program == V2D_PROG_SOLID && c[0].blend == V2D_BLEND_ALPHA);
    CHECK(c[1].program == V2D_PROG_SOLID && c[1].blend == V2D_BLEND_ADDITIVE && c[1].quad_count == 2u);
    CHECK(c[2].program == V2D_PROG_SOLID && c[2].blend == V2D_BLEND_MULTIPLIED);
    CHECK(c[3].program == V2D_PROG_SOLID && c[3].blend == V2D_BLEND_ALPHA);

    /* Same mode repeated keeps one run. */
    setup();
    BeginBlendMode(BLEND_ADD_COLORS);
    DrawRectangle(0, 0, 10, 10, RED);
    BeginBlendMode(BLEND_ADD_COLORS);
    DrawRectangle(0, 10, 10, 10, RED);
    c = flush_cmds(&n);
    CHECK(n == 1u && c[0].blend == V2D_BLEND_ADD_COLORS && c[0].quad_count == 2u);

    /* Sprites use the active blend as well (program RGBA). */
    setup();
    Texture2D tex = { 5u, 10, 10, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    BeginBlendMode(BLEND_SUBTRACT_COLORS);
    DrawTexture(tex, 0, 0, WHITE);
    DrawRectangle(0, 20, 10, 10, WHITE);
    EndBlendMode();
    DrawTexture(tex, 0, 40, WHITE);
    c = flush_cmds(&n);
    CHECK(n == 3u);
    CHECK(c[0].program == V2D_PROG_RGBA && c[0].blend == V2D_BLEND_SUBTRACT_COLORS);
    CHECK(c[0].u.run.texture == 5u);
    CHECK(c[1].program == V2D_PROG_SOLID && c[1].blend == V2D_BLEND_SUBTRACT_COLORS);
    CHECK(c[2].program == V2D_PROG_RGBA && c[2].blend == V2D_BLEND_ALPHA);

    v2d__draw_set_batch(NULL);
    if (s_failures) {
        fprintf(stderr, "test_blend: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_blend: ok\n");
    return 0;
}
