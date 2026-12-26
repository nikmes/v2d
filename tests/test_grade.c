#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raylib.h"
#include "v2d.h"
#include "v2d_batch.h"
#include "v2d_draw.h"
#include "v2d_vertex.h"

static int s_failures;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static int s_logs;
static char s_last_log[192];

void TraceLog(int logLevel, const char *text, ...)
{
    (void)logLevel;
    va_list ap;
    va_start(ap, text);
    s_logs++;
    if (text) vsnprintf(s_last_log, sizeof(s_last_log), text, ap);
    va_end(ap);
}

int v2d__gfx_texture_is_cube(uint32_t handle)
{
    return handle == 0x20000u;
}

static uint8_t s_vmem[64 * 1024];
static uint8_t s_cmem[4096];
static V2dBatch s_batch;

static const Texture2D k_tex = { 0x10001u, 64, 32, 0, 0 };
static const Texture2D k_tex2 = { 0x10002u, 64, 32, 0, 0 };
static const Rectangle k_src = { 8.0f, 4.0f, 32.0f, 16.0f };
static const Rectangle k_dst = { 10.0f, 20.0f, 64.0f, 32.0f };

static void reset_batch(void)
{
    v2d_batch_init(&s_batch, s_vmem, sizeof(s_vmem), s_cmem, sizeof(s_cmem), 960, 544);
    v2d__draw_set_batch(&s_batch);
    v2d__draw_set_blend(V2D_BLEND_ALPHA);
}

static void check_vert(const V2dVertex *v, float x, float y, float u, float vv)
{
    CHECK(v->x == v2d_s16_subpixel(x));
    CHECK(v->y == v2d_s16_subpixel(y));
    CHECK(v->u == v2d_f16_from_float(u));
    CHECK(v->v == v2d_f16_from_float(vv));
    CHECK(v->r == 255 && v->g == 255 && v->b == 255 && v->a == 255);
}

static void test_command_fields(void)
{
    reset_batch();
    V2dGradeParams p = { 1.5f, 0.8f, 0.5f };
    v2d_grade_draw(k_tex, k_src, k_dst, &p);
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 1u);
    const V2dDrawCmd *cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].kind == V2D_CMD_RUN);
    CHECK(cmd[0].program == V2D_PROG_GRADE);
    CHECK(cmd[0].blend == V2D_BLEND_NORMAL);
    CHECK(cmd[0].reserved == 0);
    CHECK(cmd[0].u.grade.texture == k_tex.id);
    CHECK(cmd[0].u.grade.brightness == 1.5f);
    CHECK(cmd[0].u.grade.contrast == 0.8f);
    CHECK(cmd[0].u.grade.saturation == 0.5f);
    CHECK(cmd[0].first_vertex == 0u && cmd[0].vertex_count == 4u && cmd[0].quad_count == 1u);

    const V2dVertex *v = (const V2dVertex *)s_vmem;
    check_vert(&v[0], 10.0f, 20.0f, 8.0f / 64.0f, 4.0f / 32.0f);
    check_vert(&v[1], 74.0f, 20.0f, 40.0f / 64.0f, 4.0f / 32.0f);
    check_vert(&v[2], 10.0f, 52.0f, 8.0f / 64.0f, 20.0f / 32.0f);
    check_vert(&v[3], 74.0f, 52.0f, 40.0f / 64.0f, 20.0f / 32.0f);
}

static void test_defaults_and_clamp(void)
{
    reset_batch();
    v2d_grade_draw(k_tex, k_src, k_dst, NULL);
    v2d_flush();
    const V2dDrawCmd *cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].u.grade.brightness == 1.0f);
    CHECK(cmd[0].u.grade.contrast == 1.0f);
    CHECK(cmd[0].u.grade.saturation == 1.0f);

    reset_batch();
    V2dGradeParams lo = { -3.0f, 0.0f, 0.25f };
    v2d_grade_draw(k_tex, k_src, k_dst, &lo);
    v2d_flush();
    cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].u.grade.brightness == 0.0f);
    CHECK(cmd[0].u.grade.contrast == 0.0f);
    CHECK(cmd[0].u.grade.saturation == 0.25f);

    reset_batch();
    V2dGradeParams hi = { 5.0f, 2.0f, 0.0f / 0.0f };
    v2d_grade_draw(k_tex, k_src, k_dst, &hi);
    v2d_flush();
    cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].u.grade.brightness == 2.0f);
    CHECK(cmd[0].u.grade.contrast == 2.0f);
    CHECK(cmd[0].u.grade.saturation == 1.0f);
}

static void test_flip_geometry(void)
{
    static V2dVertex ref[4];
    Rectangle src = { 8.0f, 4.0f, -32.0f, 16.0f };
    Rectangle dst = { 10.0f, 20.0f, -64.0f, 32.0f };

    reset_batch();
    DrawTexturePro(k_tex, src, dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    v2d_flush();
    memcpy(ref, s_vmem, sizeof(ref));

    reset_batch();
    V2dGradeParams p = { 1.2f, 0.9f, 0.6f };
    v2d_grade_draw(k_tex, src, dst, &p);
    v2d_flush();
    CHECK(memcmp(s_vmem, ref, sizeof(ref)) == 0);

    Rectangle src_h = { 8.0f, 4.0f, 32.0f, -16.0f };
    reset_batch();
    DrawTexturePro(k_tex, src_h, k_dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    v2d_flush();
    memcpy(ref, s_vmem, sizeof(ref));
    reset_batch();
    v2d_grade_draw(k_tex, src_h, k_dst, &p);
    v2d_flush();
    CHECK(memcmp(s_vmem, ref, sizeof(ref)) == 0);
}

static void test_validation_warnings(void)
{
    int logs;
    reset_batch();
    s_logs = 0;
    Texture2D bad = { 0u, 64, 32, 0, 0 };
    v2d_grade_draw(bad, k_src, k_dst, NULL);
    v2d_grade_draw(bad, k_src, k_dst, NULL);
    logs = s_logs;
    CHECK(logs == 1);
    CHECK(strstr(s_last_log, "invalid texture") != NULL);
    Texture2D zero_size = { 0x10003u, 0, 32, 0, 0 };
    v2d_grade_draw(zero_size, k_src, k_dst, NULL);
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 0u);
    CHECK(s_logs == logs);

    reset_batch();
    s_logs = 0;
    Texture2D cube = { 0x20000u, 64, 64, 0, 0 };
    v2d_grade_draw(cube, k_src, k_dst, NULL);
    v2d_grade_draw(cube, k_src, k_dst, NULL);
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 0u);
    CHECK(s_logs == 1);
    CHECK(strstr(s_last_log, "cubemap") != NULL);
}

static void test_blend_order_splitting(void)
{
    reset_batch();
    v2d_draw_quad(0.0f, 0.0f, 10.0f, 10.0f, 0xFF0000FFu);
    V2dGradeParams p1 = { 1.1f, 1.0f, 0.8f };
    V2dGradeParams p2 = { 1.1f, 1.0f, 0.5f };
    v2d_grade_draw(k_tex, k_src, k_dst, &p1);
    v2d_grade_draw(k_tex, k_src, k_dst, &p1);
    v2d_grade_draw(k_tex, k_src, k_dst, &p2);
    v2d_grade_draw(k_tex2, k_src, k_dst, &p2);
    v2d_draw_quad(0.0f, 0.0f, 10.0f, 10.0f, 0xFF0000FFu);
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 5u);
    const V2dDrawCmd *c = v2d_batch_commands(&s_batch);
    CHECK(c[0].program == V2D_PROG_SOLID && c[0].quad_count == 1u && c[0].reserved == 0);
    CHECK(c[1].program == V2D_PROG_GRADE && c[1].quad_count == 2u);
    CHECK(c[1].u.grade.saturation == 0.8f && c[1].first_vertex == 4u);
    CHECK(c[2].program == V2D_PROG_GRADE && c[2].quad_count == 1u);
    CHECK(c[2].u.grade.saturation == 0.5f && c[2].first_vertex == 12u);
    CHECK(c[3].program == V2D_PROG_GRADE && c[3].u.grade.texture == k_tex2.id);
    CHECK(c[3].first_vertex == 16u);
    CHECK(c[4].program == V2D_PROG_SOLID && c[4].first_vertex == 20u);

    reset_batch();
    v2d_grade_draw(k_tex, k_src, k_dst, &p1);
    BeginBlendMode(BLEND_ADDITIVE);
    v2d_grade_draw(k_tex, k_src, k_dst, &p1);
    EndBlendMode();
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 2u);
    c = v2d_batch_commands(&s_batch);
    CHECK(c[0].blend == V2D_BLEND_NORMAL);
    CHECK(c[1].blend == V2D_BLEND_ADDITIVE);
}

static void test_batch_error_path(void)
{
    static uint8_t tiny_cmem[8];
    V2dBatch tb;
    v2d_batch_init(&tb, s_vmem, sizeof(s_vmem), tiny_cmem, sizeof(tiny_cmem), 960, 544);
    v2d__draw_set_batch(&tb);
    v2d_grade_draw(k_tex, k_src, k_dst, NULL);
    v2d_grade_draw(k_tex, k_src, k_dst, NULL);
    v2d_flush();
    CHECK(v2d_batch_error(&tb) == 1);
    v2d_grade_draw(k_tex, k_src, k_dst, NULL);
    v2d_flush();
    CHECK(v2d_batch_error(&tb) == 1);

    static uint8_t tiny_vmem[16];
    v2d_batch_init(&tb, tiny_vmem, sizeof(tiny_vmem), s_cmem, sizeof(s_cmem), 960, 544);
    v2d__draw_set_batch(&tb);
    v2d_grade_draw(k_tex, k_src, k_dst, NULL);
    v2d_flush();
    CHECK(v2d_batch_error(&tb) == 1);
    v2d__draw_set_batch(NULL);
}

int main(void)
{
    test_command_fields();
    test_defaults_and_clamp();
    test_flip_geometry();
    test_validation_warnings();
    test_blend_order_splitting();
    test_batch_error_path();
    if (s_failures) {
        fprintf(stderr, "test_grade: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_grade: ok\n");
    return 0;
}
