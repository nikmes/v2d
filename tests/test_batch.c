#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "v2d_batch.h"
#include "v2d_vertex.h"

static int s_failures;
static uint8_t s_vmem[64 * 1024];
static uint8_t s_cmem[4096];
static uint8_t s_big_vmem[800000];
static uint8_t s_big_cmem[4096];

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static void test_quad_ib(void)
{
    uint16_t ib[12];
    v2d_batch_build_quad_ib(ib, 2u);
    CHECK(ib[0] == 0 && ib[1] == 1 && ib[2] == 2);
    CHECK(ib[3] == 1 && ib[4] == 3 && ib[5] == 2);
    CHECK(ib[6] == 4 && ib[7] == 5 && ib[8] == 6);
    CHECK(ib[9] == 5 && ib[10] == 7 && ib[11] == 6);
}

static void test_new_scene(void)
{
    static uint8_t vmem[16 * 1024];
    static uint8_t cmem[4 * 1024];
    V2dBatch b;
    v2d_batch_init(&b, vmem, sizeof(vmem), cmem, sizeof(cmem), 960, 544);
    CHECK(v2d_batch_add_quad(&b, 0, 0, 10, 10, 0xFFFFFFFFu) == 0);
    v2d_batch_flush(&b);
    CHECK(v2d_batch_command_count(&b) == 1u);
    uint32_t used_before = v2d_ring_used(&b.vertex_ring);

    v2d_batch_new_scene(&b, 320, 180);
    CHECK(b.width == 320 && b.height == 180);
    CHECK(v2d_batch_command_count(&b) == 1u); /* rings preserved */
    CHECK(v2d_ring_used(&b.vertex_ring) == used_before);

    /* New draws continue after the previous scene's vertices. */
    CHECK(v2d_batch_add_quad(&b, 0, 0, 10, 10, 0xFFFFFFFFu) == 0);
    v2d_batch_flush(&b);
    CHECK(v2d_batch_command_count(&b) == 2u);
    const V2dDrawCmd *c = v2d_batch_commands(&b);
    CHECK(c[1].first_vertex == 4u);

    /* Scissor state is reset by a scene switch (smaller target). */
    V2dBatch s;
    v2d_batch_init(&s, vmem, sizeof(vmem), cmem, sizeof(cmem), 960, 544);
    v2d_batch_set_scissor(&s, 0, 0, 500, 500);
    v2d_batch_set_scissor(&s, 0, 0, 500, 500); /* suppressed while active */
    CHECK(v2d_batch_command_count(&s) == 1u);
    v2d_batch_new_scene(&s, 320, 180);
    CHECK(s.scissor_active == 0);
    v2d_batch_set_scissor(&s, 0, 0, 500, 500);
    CHECK(v2d_batch_command_count(&s) == 2u);
    const V2dDrawCmd *sc = v2d_batch_commands(&s);
    CHECK(sc[1].u.scissor[2] == 320 && sc[1].u.scissor[3] == 180); /* clamped to new target */
}

int main(void)
{
    test_quad_ib();
    test_new_scene();
    V2dBatch b;
    v2d_batch_init(&b, s_vmem, sizeof(s_vmem), s_cmem, sizeof(s_cmem), 960, 544);
    CHECK(v2d_batch_command_count(&b) == 0u);
    CHECK(v2d_batch_error(&b) == 0);

    CHECK(v2d_batch_add_quad(&b, 10.0f, 20.0f, 30.0f, 40.0f, 0x11223344u) == 0);
    v2d_batch_flush(&b);
    CHECK(v2d_batch_command_count(&b) == 1u);
    const V2dDrawCmd *cmd = v2d_batch_commands(&b);
    CHECK(cmd[0].kind == V2D_CMD_RUN);
    CHECK(cmd[0].program == V2D_PROG_SOLID);
    CHECK(cmd[0].blend == V2D_BLEND_NORMAL);
    CHECK(cmd[0].first_vertex == 0u);
    CHECK(cmd[0].vertex_count == 4u);
    CHECK(cmd[0].quad_count == 1u);

    const V2dVertex *v = (const V2dVertex *)s_vmem;
    CHECK(v[0].x == 160);
    CHECK(v[0].y == 320);
    CHECK(v[0].r == v2d_premultiply(0x11, 0x44));
    CHECK(v[0].a == 0x44);
    CHECK(v[1].x == v2d_s16_subpixel(40.0f));
    CHECK(v[2].y == v2d_s16_subpixel(60.0f));
    CHECK(v[3].x == v2d_s16_subpixel(40.0f));
    CHECK(v[3].y == v2d_s16_subpixel(60.0f));

    /* Consecutive same-state quads merge into one run. */
    v2d_batch_reset(&b);
    CHECK(v2d_batch_add_quad(&b, 0, 0, 10, 10, 0xFFFFFFFFu) == 0);
    CHECK(v2d_batch_add_quad(&b, 10, 0, 10, 10, 0xFFFFFFFFu) == 0);
    v2d_batch_flush(&b);
    CHECK(v2d_batch_command_count(&b) == 1u);
    cmd = v2d_batch_commands(&b);
    CHECK(cmd[0].quad_count == 2u);
    CHECK(cmd[0].vertex_count == 8u);

    /* A state change splits the run. */
    v2d_batch_reset(&b);
    CHECK(v2d_batch_add_quad(&b, 0, 0, 10, 10, 0xFFFFFFFFu) == 0);
    v2d_batch_set_state(&b, V2D_PROG_SOLID, V2D_BLEND_NONE);
    CHECK(v2d_batch_add_quad(&b, 0, 0, 10, 10, 0xFFFFFFFFu) == 0);
    v2d_batch_flush(&b);
    CHECK(v2d_batch_command_count(&b) == 2u);
    cmd = v2d_batch_commands(&b);
    CHECK(cmd[0].blend == V2D_BLEND_NORMAL);
    CHECK(cmd[1].blend == V2D_BLEND_NONE);
    CHECK(cmd[0].first_vertex == 0u);
    CHECK(cmd[1].first_vertex == 4u);

    /* Clear forces the open run out and records a CLEAR command in order. */
    v2d_batch_reset(&b);
    CHECK(v2d_batch_add_quad(&b, 0, 0, 10, 10, 0xFFFFFFFFu) == 0);
    v2d_batch_clear(&b, 0.25f, 0.5f, 0.75f, 1.0f);
    CHECK(v2d_batch_add_quad(&b, 0, 0, 10, 10, 0xFFFFFFFFu) == 0);
    v2d_batch_flush(&b);
    CHECK(v2d_batch_command_count(&b) == 3u);
    cmd = v2d_batch_commands(&b);
    CHECK(cmd[0].kind == V2D_CMD_RUN);
    CHECK(cmd[1].kind == V2D_CMD_CLEAR);
    CHECK(cmd[1].program == V2D_PROG_CLEAR);
    CHECK(cmd[1].blend == V2D_BLEND_NONE);
    CHECK(cmd[1].u.clear_color[0] == 0.25f);
    CHECK(cmd[1].u.clear_color[1] == 0.5f);
    CHECK(cmd[1].u.clear_color[2] == 0.75f);
    CHECK(cmd[1].u.clear_color[3] == 1.0f);
    CHECK(cmd[2].kind == V2D_CMD_RUN);

    /* Empty batch produces no commands. */
    v2d_batch_reset(&b);
    v2d_batch_flush(&b);
    CHECK(v2d_batch_command_count(&b) == 0u);

    /* Run cap: 16,000 quads per run, next quad starts a new run. */
    v2d_batch_init(&b, s_big_vmem, sizeof(s_big_vmem), s_big_cmem, sizeof(s_big_cmem), 960, 544);
    for (uint32_t i = 0; i < V2D_BATCH_MAX_QUADS + 1u; i++) {
        CHECK(v2d_batch_add_quad(&b, 0, 0, 1, 1, 0xFFFFFFFFu) == 0);
    }
    v2d_batch_flush(&b);
    CHECK(v2d_batch_error(&b) == 0);
    CHECK(v2d_batch_command_count(&b) == 2u);
    cmd = v2d_batch_commands(&b);
    CHECK(cmd[0].quad_count == V2D_BATCH_MAX_QUADS);
    CHECK(cmd[0].vertex_count == V2D_BATCH_MAX_QUADS * 4u);
    CHECK(cmd[0].first_vertex == 0u);
    CHECK(cmd[1].quad_count == 1u);
    CHECK(cmd[1].first_vertex == V2D_BATCH_MAX_QUADS * 4u);
    CHECK(cmd[0].vertex_count * V2D_VERTEX_STRIDE <= sizeof(s_big_vmem));

    /* Vertex ring overflow sets error and drops. */
    uint8_t tiny_v[64];
    uint8_t tiny_c[64];
    v2d_batch_init(&b, tiny_v, sizeof(tiny_v), tiny_c, sizeof(tiny_c), 960, 544);
    CHECK(v2d_batch_add_quad(&b, 0, 0, 1, 1, 0xFFFFFFFFu) == 0);
    CHECK(v2d_batch_add_quad(&b, 0, 0, 1, 1, 0xFFFFFFFFu) == -1);
    CHECK(v2d_batch_error(&b) == 1);
    CHECK(v2d_batch_add_quad(&b, 0, 0, 1, 1, 0xFFFFFFFFu) == -1);
    v2d_batch_reset(&b);
    CHECK(v2d_batch_error(&b) == 0);

    /* Command ring overflow sets error on flush. */
    v2d_batch_init(&b, s_vmem, sizeof(s_vmem), tiny_c, 16, 960, 544);
    CHECK(v2d_batch_add_quad(&b, 0, 0, 1, 1, 0xFFFFFFFFu) == 0);
    v2d_batch_flush(&b);
    CHECK(v2d_batch_error(&b) == 1);
    CHECK(v2d_batch_command_count(&b) == 0u);

    if (s_failures) {
        fprintf(stderr, "test_batch: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_batch: ok\n");
    return 0;
}
