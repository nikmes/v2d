#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "v2d_batch.h"
#include "v2d_vertex.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static uint8_t s_vf[256 * 1024];
static uint8_t s_vr[256 * 1024];
static uint8_t s_cf[16 * 1024];
static uint8_t s_cr[16 * 1024];

static uint32_t pack_rgba(unsigned r, unsigned g, unsigned b, unsigned a)
{
    return (r << 24) | (g << 16) | (b << 8) | a;
}

static void init_pair(V2dBatch *bf, V2dBatch *br)
{
    memset(s_vf, 0xAA, sizeof(s_vf));
    memset(s_vr, 0xAA, sizeof(s_vr));
    memset(s_cf, 0xAA, sizeof(s_cf));
    memset(s_cr, 0xAA, sizeof(s_cr));
    v2d_batch_init(bf, s_vf, sizeof(s_vf), s_cf, sizeof(s_cf), 960, 544);
    v2d_batch_init(br, s_vr, sizeof(s_vr), s_cr, sizeof(s_cr), 960, 544);
}

static void compare_batches(V2dBatch *bf, V2dBatch *br, const char *what)
{
    uint32_t vused = v2d_ring_used(&bf->vertex_ring);
    uint32_t ccount = v2d_batch_command_count(bf);
    CHECK(vused == v2d_ring_used(&br->vertex_ring));
    CHECK(ccount == v2d_batch_command_count(br));
    if (vused != v2d_ring_used(&br->vertex_ring) || ccount != v2d_batch_command_count(br)) {
        fprintf(stderr, "  mismatch in %s (fast used=%u cmds=%u ref used=%u cmds=%u)\n", what,
                vused, ccount, v2d_ring_used(&br->vertex_ring), v2d_batch_command_count(br));
        return;
    }
    if (memcmp(s_vf, s_vr, vused) != 0) {
        fprintf(stderr, "  vertex bytes differ in %s (%u bytes)\n", what, vused);
        s_failures++;
    }
    const V2dDrawCmd *cf = v2d_batch_commands(bf);
    const V2dDrawCmd *cr = v2d_batch_commands(br);
    if (ccount > 0 && memcmp(cf, cr, (size_t)ccount * sizeof(V2dDrawCmd)) != 0) {
        fprintf(stderr, "  command bytes differ in %s (%u cmds)\n", what, ccount);
        s_failures++;
    }
}

static V2dBatchVert make_vert(float x, float y, float u, float v, uint32_t rgba)
{
    V2dBatchVert out = { x, y, u, v, rgba };
    return out;
}

static void ref_add_quad(V2dBatch *b, float x0, float y0, float x1, float y1,
                         float x2, float y2, float x3, float y3,
                         float u0, float v0, float u1, float v1, uint32_t rgba)
{
    V2dBatchVert v[4] = {
        make_vert(x0, y0, u0, v0, rgba),
        make_vert(x1, y1, u1, v0, rgba),
        make_vert(x2, y2, u0, v1, rgba),
        make_vert(x3, y3, u1, v1, rgba),
    };
    v2d_batch_add_quad_verts(b, v);
}

static void test_basic_quad_equivalence(void)
{
    static const uint32_t colors[] = {
        0xFFFFFFFFu, 0x11223344u, 0xFF000080u, 0x00000000u, 0x80C04020u, 0x010203FEu,
    };
    static const float uv_cases[][4] = {
        { 0.0f, 0.0f, 0.0f, 0.0f },
        { 0.0f, 0.0f, 1.0f, 1.0f },
        { 0.25f, 0.5f, 0.75f, 0.125f },
        { -1.5f, 2.25f, 3.0f, 4.5f },
    };
    for (size_t c = 0; c < sizeof(colors) / sizeof(colors[0]); c++) {
        for (size_t u = 0; u < sizeof(uv_cases) / sizeof(uv_cases[0]); u++) {
            V2dBatch bf, br;
            init_pair(&bf, &br);
            float x0 = 10.25f, y0 = 20.5f, x1 = 110.75f, y1 = 21.125f;
            float x2 = -30.0f, y2 = 220.0f, x3 = 940.5f, y3 = 530.25f;
            CHECK(v2d_batch_add_quad_fast(&bf, x0, y0, x1, y1, x2, y2, x3, y3,
                                          uv_cases[u][0], uv_cases[u][1], uv_cases[u][2],
                                          uv_cases[u][3], colors[c]) == 0);
            ref_add_quad(&br, x0, y0, x1, y1, x2, y2, x3, y3, uv_cases[u][0], uv_cases[u][1],
                         uv_cases[u][2], uv_cases[u][3], colors[c]);
            compare_batches(&bf, &br, "quad");
            v2d_batch_flush(&bf);
            v2d_batch_flush(&br);
            compare_batches(&bf, &br, "quad flushed");
        }
    }
}

static void test_triangle_equivalence(void)
{
    static const uint32_t colors[] = { 0xFFFFFFFFu, 0xFF000080u, 0x80C04020u, 0x00000000u };
    for (size_t c = 0; c < sizeof(colors) / sizeof(colors[0]); c++) {
        V2dBatch bf, br;
        init_pair(&bf, &br);
        CHECK(v2d_batch_add_tri_solid(&bf, 3.5f, 4.25f, 100.0f, 5.0f, -20.75f, 80.5f,
                                      colors[c]) == 0);
        V2dBatchVert tri[3] = {
            make_vert(3.5f, 4.25f, 0.0f, 0.0f, colors[c]),
            make_vert(100.0f, 5.0f, 0.0f, 0.0f, colors[c]),
            make_vert(-20.75f, 80.5f, 0.0f, 0.0f, colors[c]),
        };
        v2d_batch_add_triangle_verts(&br, tri);
        compare_batches(&bf, &br, "triangle");
        const V2dVertex *vf = (const V2dVertex *)s_vf;
        const V2dVertex *vr = (const V2dVertex *)s_vr;
        CHECK(vf[2].x == vr[2].x && vf[2].y == vr[2].y);
        CHECK(vf[3].x == vf[2].x && vf[3].y == vf[2].y);
    }
}

static void test_add_quad_equivalence(void)
{
    V2dBatch bf, br;
    init_pair(&bf, &br);
    CHECK(v2d_batch_add_quad(&bf, 10.5f, 20.25f, 30.0f, 40.0f, 0x80112233u) == 0);
    V2dBatchVert v[4] = {
        make_vert(10.5f, 20.25f, 0.0f, 0.0f, 0x80112233u),
        make_vert(40.5f, 20.25f, 1.0f, 0.0f, 0x80112233u),
        make_vert(10.5f, 60.25f, 0.0f, 1.0f, 0x80112233u),
        make_vert(40.5f, 60.25f, 1.0f, 1.0f, 0x80112233u),
    };
    v2d_batch_add_quad_verts(&br, v);
    compare_batches(&bf, &br, "add_quad");
}

static void test_camera_equivalence(void)
{
    V2dBatch bf, br;
    init_pair(&bf, &br);
    float cam[6] = { 100.0f, 200.0f, 50.0f, 75.0f, 37.5f, 1.75f };
    v2d_batch_set_camera(&bf, cam[0], cam[1], cam[2], cam[3], cam[4], cam[5]);
    v2d_batch_set_camera(&br, cam[0], cam[1], cam[2], cam[3], cam[4], cam[5]);
    for (int i = 0; i < 20; i++) {
        float x = (float)(i * 13 - 50);
        float y = (float)(i * 7 + 3);
        uint32_t rgba = pack_rgba((unsigned)(i * 9), 80, 200, (unsigned)(i * 10));
        v2d_batch_add_quad_fast(&bf, x, y, x + 24.0f, y, x, y + 16.0f, x + 24.0f, y + 16.0f,
                                0.0f, 0.0f, 1.0f, 1.0f, rgba);
        ref_add_quad(&br, x, y, x + 24.0f, y, x, y + 16.0f, x + 24.0f, y + 16.0f, 0.0f, 0.0f,
                     1.0f, 1.0f, rgba);
    }
    compare_batches(&bf, &br, "camera");
    v2d_batch_clear_camera(&bf);
    v2d_batch_clear_camera(&br);
}

static uint32_t next_rand(uint32_t *state)
{
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static float rand_range(uint32_t *state, float lo, float hi)
{
    uint32_t r = next_rand(state);
    return lo + (hi - lo) * ((float)(r & 0xFFFFFFu) / 16777215.0f);
}

static void test_fuzz(void)
{
    V2dBatch bf, br;
    init_pair(&bf, &br);
    uint32_t rng = 0x12345678u;
    for (int i = 0; i < 300; i++) {
        if (i == 100) {
            v2d_batch_set_camera(&bf, rand_range(&rng, -200, 200), rand_range(&rng, -200, 200),
                                 rand_range(&rng, -50, 50), rand_range(&rng, -50, 50),
                                 rand_range(&rng, -180, 180), rand_range(&rng, 0.25f, 3.0f));
            v2d_batch_set_camera(&br, bf.camera.offset_x, bf.camera.offset_y,
                                 bf.camera.target_x, bf.camera.target_y,
                                 bf.camera.rotation_deg, bf.camera.zoom);
        }
        float x0 = rand_range(&rng, -100, 1000), y0 = rand_range(&rng, -100, 600);
        float x1 = rand_range(&rng, -100, 1000), y1 = rand_range(&rng, -100, 600);
        float x2 = rand_range(&rng, -100, 1000), y2 = rand_range(&rng, -100, 600);
        float x3 = rand_range(&rng, -100, 1000), y3 = rand_range(&rng, -100, 600);
        float u0 = rand_range(&rng, -2, 2), v0 = rand_range(&rng, -2, 2);
        float u1 = rand_range(&rng, -2, 2), v1 = rand_range(&rng, -2, 2);
        uint32_t rgba = next_rand(&rng);
        if (i == 105) {
            v2d_batch_clear_camera(&bf);
            v2d_batch_clear_camera(&br);
        }
        if (i % 3 == 0) {
            v2d_batch_add_tri_solid(&bf, x0, y0, x1, y1, x2, y2, rgba);
            V2dBatchVert tri[3] = {
                make_vert(x0, y0, 0.0f, 0.0f, rgba),
                make_vert(x1, y1, 0.0f, 0.0f, rgba),
                make_vert(x2, y2, 0.0f, 0.0f, rgba),
            };
            v2d_batch_add_triangle_verts(&br, tri);
        } else {
            v2d_batch_add_quad_fast(&bf, x0, y0, x1, y1, x2, y2, x3, y3, u0, v0, u1, v1,
                                    rgba);
            ref_add_quad(&br, x0, y0, x1, y1, x2, y2, x3, y3, u0, v0, u1, v1, rgba);
        }
        if (bf.error || br.error) {
            CHECK(bf.error == br.error);
            break;
        }
    }
    v2d_batch_flush(&bf);
    v2d_batch_flush(&br);
    compare_batches(&bf, &br, "fuzz");
}

static void test_max_quads_split(void)
{
    static uint8_t vf[450 * 1024];
    static uint8_t vr[450 * 1024];
    static uint8_t cf[4096];
    static uint8_t cr[4096];
    V2dBatch bf, br;
    v2d_batch_init(&bf, vf, sizeof(vf), cf, sizeof(cf), 960, 544);
    v2d_batch_init(&br, vr, sizeof(vr), cr, sizeof(cr), 960, 544);
    for (uint32_t i = 0; i < V2D_BATCH_MAX_QUADS + 1u; i++) {
        float x = (float)(i % 1000);
        float y = (float)((i * 7u) % 500);
        if (v2d_batch_add_quad_fast(&bf, x, y, x + 4.0f, y, x, y + 4.0f, x + 4.0f, y + 4.0f,
                                    0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFFu) != 0) {
            CHECK(0);
            break;
        }
        ref_add_quad(&br, x, y, x + 4.0f, y, x, y + 4.0f, x + 4.0f, y + 4.0f, 0.0f, 0.0f,
                     1.0f, 1.0f, 0xFFFFFFFFu);
    }
    v2d_batch_flush(&bf);
    v2d_batch_flush(&br);
    CHECK(v2d_batch_command_count(&bf) == 2u);
    CHECK(v2d_batch_command_count(&br) == 2u);
    CHECK(memcmp(vf, vr, v2d_ring_used(&bf.vertex_ring)) == 0);
    const V2dDrawCmd *q = v2d_batch_commands(&bf);
    CHECK(q[0].quad_count == V2D_BATCH_MAX_QUADS);
    CHECK(q[1].quad_count == 1u);
    CHECK(q[0].first_vertex == 0u);
    CHECK(q[1].first_vertex == V2D_BATCH_MAX_QUADS * 4u);
}

static void test_ring_full_equivalence(void)
{
    static uint8_t vf[2 * 48];
    static uint8_t vr[2 * 48];
    static uint8_t cm[256];
    V2dBatch bf, br;
    v2d_batch_init(&bf, vf, sizeof(vf), cm, sizeof(cm), 960, 544);
    v2d_batch_init(&br, vr, sizeof(vr), cm, sizeof(cm), 960, 544);
    for (int i = 0; i < 3; i++) {
        int rf = v2d_batch_add_quad_fast(&bf, 0, 0, 4, 0, 0, 4, 4, 4, 0, 0, 1, 1, 0xFFFFFFFFu);
        V2dBatchVert q[4] = {
            make_vert(0, 0, 0, 0, 0xFFFFFFFFu), make_vert(4, 0, 1, 0, 0xFFFFFFFFu),
            make_vert(0, 4, 0, 1, 0xFFFFFFFFu), make_vert(4, 4, 1, 1, 0xFFFFFFFFu),
        };
        int rr = v2d_batch_add_quad_verts(&br, q);
        CHECK(rf == rr);
        CHECK(bf.error == br.error);
        if (i < 2) CHECK(rf == 0);
    }
    CHECK(bf.error == 1 && br.error == 1);
}

int main(void)
{
    test_basic_quad_equivalence();
    test_triangle_equivalence();
    test_add_quad_equivalence();
    test_camera_equivalence();
    test_fuzz();
    test_max_quads_split();
    test_ring_full_equivalence();

    if (s_failures) {
        fprintf(stderr, "test_batch_fast: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_batch_fast: ok\n");
    return 0;
}
