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

static void check_white(const V2dVertex *v)
{
    CHECK(v->r == 255 && v->g == 255 && v->b == 255 && v->a == 255);
}

static void check_vert(const V2dVertex *v, float x, float y, float u, float vv)
{
    CHECK(v->x == v2d_s16_subpixel(x));
    CHECK(v->y == v2d_s16_subpixel(y));
    CHECK(v->u == v2d_f16_from_float(u));
    CHECK(v->v == v2d_f16_from_float(vv));
    check_white(v);
}

static void test_none_matches_draw_texture_pro(void)
{
    static V2dVertex pro_verts[4];
    V2dDrawCmd pro_cmd;

    reset_batch();
    DrawTexturePro(k_tex, k_src, k_dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 1u);
    pro_cmd = v2d_batch_commands(&s_batch)[0];
    memcpy(pro_verts, s_vmem, sizeof(pro_verts));

    reset_batch();
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_NONE, NULL);
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 1u);
    const V2dDrawCmd *cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].kind == V2D_CMD_RUN);
    CHECK(cmd[0].program == V2D_PROG_RGBA);
    CHECK(cmd[0].blend == V2D_BLEND_NORMAL);
    CHECK(cmd[0].u.run.texture == k_tex.id);
    CHECK(cmd[0].u.run.effect == 0u);
    CHECK(cmd[0].u.run.strength == 0.0f && cmd[0].u.run.time == 0.0f);
    CHECK(memcmp(&cmd[0], &pro_cmd, sizeof(V2dDrawCmd)) == 0);
    CHECK(memcmp(s_vmem, pro_verts, sizeof(pro_verts)) == 0);
}

static void test_effect_quad_fields(void)
{
    reset_batch();
    V2dEffectParams p = { 0.5f, 1.25f };
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_SCANLINES, &p);
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 1u);
    const V2dDrawCmd *cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].kind == V2D_CMD_RUN);
    CHECK(cmd[0].program == V2D_PROG_EFFECT);
    CHECK(cmd[0].blend == V2D_BLEND_NORMAL);
    CHECK(cmd[0].first_vertex == 0u && cmd[0].vertex_count == 4u && cmd[0].quad_count == 1u);
    CHECK(cmd[0].u.run.texture == k_tex.id);
    CHECK(cmd[0].u.run.effect == V2D_EFFECT_SCANLINES);
    CHECK(cmd[0].u.run.strength == 0.5f && cmd[0].u.run.time == 1.25f);

    const V2dVertex *v = (const V2dVertex *)s_vmem;
    check_vert(&v[0], 10.0f, 20.0f, 8.0f / 64.0f, 4.0f / 32.0f);
    check_vert(&v[1], 74.0f, 20.0f, 40.0f / 64.0f, 4.0f / 32.0f);
    check_vert(&v[2], 10.0f, 52.0f, 8.0f / 64.0f, 20.0f / 32.0f);
    check_vert(&v[3], 74.0f, 52.0f, 40.0f / 64.0f, 20.0f / 32.0f);
}

static void test_params_and_clamp(void)
{
    reset_batch();
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_VIGNETTE, NULL);
    v2d_flush();
    const V2dDrawCmd *cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].u.run.effect == V2D_EFFECT_VIGNETTE);
    CHECK(cmd[0].u.run.strength == 1.0f && cmd[0].u.run.time == 0.0f);

    reset_batch();
    V2dEffectParams lo = { -2.0f, 3.0f };
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_DESATURATE, &lo);
    v2d_flush();
    cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].u.run.strength == 0.0f && cmd[0].u.run.time == 3.0f);

    reset_batch();
    V2dEffectParams hi = { 4.0f, -1.0f };
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_PIXELATE, &hi);
    v2d_flush();
    cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].u.run.strength == 1.0f && cmd[0].u.run.time == -1.0f);

    reset_batch();
    V2dEffectParams nanp = { 0.0f / 0.0f, 0.0f };
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_CRT, &nanp);
    v2d_flush();
    cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].u.run.strength == 0.0f);
}

static void test_flip_geometry(void)
{
    static V2dVertex pro_verts[4];
    Rectangle src = { 8.0f, 4.0f, -32.0f, 16.0f };
    Rectangle dst = { 10.0f, 20.0f, -64.0f, 32.0f };

    reset_batch();
    DrawTexturePro(k_tex, src, dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    v2d_flush();
    memcpy(pro_verts, s_vmem, sizeof(pro_verts));

    reset_batch();
    V2dEffectParams p = { 0.75f, 0.0f };
    v2d_effect_draw(k_tex, src, dst, V2D_EFFECT_CRT, &p);
    v2d_flush();
    CHECK(memcmp(s_vmem, pro_verts, sizeof(pro_verts)) == 0);

    /* Negative source height mirrors DrawTexturePro's source.y adjustment. */
    Rectangle src_h = { 8.0f, 4.0f, 32.0f, -16.0f };
    reset_batch();
    DrawTexturePro(k_tex, src_h, k_dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    v2d_flush();
    memcpy(pro_verts, s_vmem, sizeof(pro_verts));
    reset_batch();
    v2d_effect_draw(k_tex, src_h, k_dst, V2D_EFFECT_CRT, &p);
    v2d_flush();
    CHECK(memcmp(s_vmem, pro_verts, sizeof(pro_verts)) == 0);
}

static void test_blend_and_order(void)
{
    reset_batch();
    v2d_draw_quad(0.0f, 0.0f, 10.0f, 10.0f, 0xFF0000FFu);
    V2dEffectParams p1 = { 0.5f, 0.0f };
    V2dEffectParams p2 = { 0.75f, 0.0f };
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_SCANLINES, &p1);
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_SCANLINES, &p1);
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_SCANLINES, &p2);
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_VIGNETTE, &p2);
    v2d_draw_quad(0.0f, 0.0f, 10.0f, 10.0f, 0xFF0000FFu);
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 5u);
    const V2dDrawCmd *c = v2d_batch_commands(&s_batch);
    CHECK(c[0].program == V2D_PROG_SOLID && c[0].quad_count == 1u);
    CHECK(c[1].program == V2D_PROG_EFFECT && c[1].quad_count == 2u);
    CHECK(c[1].u.run.strength == 0.5f && c[1].u.run.effect == V2D_EFFECT_SCANLINES);
    CHECK(c[1].first_vertex == 4u && c[1].vertex_count == 8u);
    CHECK(c[2].program == V2D_PROG_EFFECT && c[2].quad_count == 1u);
    CHECK(c[2].u.run.strength == 0.75f && c[2].first_vertex == 12u);
    CHECK(c[3].program == V2D_PROG_EFFECT && c[3].u.run.effect == V2D_EFFECT_VIGNETTE);
    CHECK(c[3].first_vertex == 16u);
    CHECK(c[4].program == V2D_PROG_SOLID && c[4].first_vertex == 20u);

    /* Texture change splits an effect run. */
    reset_batch();
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_PIXELATE, &p1);
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_PIXELATE, &p1);
    v2d_effect_draw(k_tex2, k_src, k_dst, V2D_EFFECT_PIXELATE, &p1);
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 2u);
    c = v2d_batch_commands(&s_batch);
    CHECK(c[0].quad_count == 2u && c[0].u.run.texture == k_tex.id);
    CHECK(c[1].quad_count == 1u && c[1].u.run.texture == k_tex2.id);

    /* Blend mode change splits an effect run and is recorded. */
    reset_batch();
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_DESATURATE, &p1);
    BeginBlendMode(BLEND_ADDITIVE);
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_DESATURATE, &p1);
    EndBlendMode();
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 2u);
    c = v2d_batch_commands(&s_batch);
    CHECK(c[0].blend == V2D_BLEND_NORMAL);
    CHECK(c[1].blend == V2D_BLEND_ADDITIVE);
}

static void test_validation_warnings(void)
{
    int logs;
    reset_batch();
    s_logs = 0;
    Texture2D bad = { 0u, 64, 32, 0, 0 };
    v2d_effect_draw(bad, k_src, k_dst, V2D_EFFECT_SCANLINES, NULL);
    v2d_effect_draw(bad, k_src, k_dst, V2D_EFFECT_SCANLINES, NULL);
    logs = s_logs;
    CHECK(logs == 1);
    CHECK(strstr(s_last_log, "invalid texture") != NULL);
    Texture2D zero_size = { 0x10003u, 0, 32, 0, 0 };
    v2d_effect_draw(zero_size, k_src, k_dst, V2D_EFFECT_SCANLINES, NULL);
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 0u);
    CHECK(s_logs == logs);

    reset_batch();
    s_logs = 0;
    Texture2D cube = { 0x20000u, 64, 64, 0, 0 };
    v2d_effect_draw(cube, k_src, k_dst, V2D_EFFECT_SCANLINES, NULL);
    v2d_effect_draw(cube, k_src, k_dst, V2D_EFFECT_SCANLINES, NULL);
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 0u);
    CHECK(s_logs == 1);
    CHECK(strstr(s_last_log, "cubemap") != NULL);

    reset_batch();
    s_logs = 0;
    v2d_effect_draw(k_tex, k_src, k_dst, (V2dEffect)99, NULL);
    v2d_effect_draw(k_tex, k_src, k_dst, (V2dEffect)99, NULL);
    v2d_flush();
    CHECK(v2d_batch_command_count(&s_batch) == 1u);
    CHECK(v2d_batch_commands(&s_batch)[0].program == V2D_PROG_RGBA);
    CHECK(s_logs == 1);
    CHECK(strstr(s_last_log, "unknown effect") != NULL);
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_NONE, NULL);
    v2d_flush();
    CHECK(s_logs == 1);
}

static void test_batch_error_path(void)
{
    static uint8_t tiny_cmem[8];
    V2dBatch tb;
    v2d_batch_init(&tb, s_vmem, sizeof(s_vmem), tiny_cmem, sizeof(tiny_cmem), 960, 544);
    v2d__draw_set_batch(&tb);
    V2dEffectParams p = { 0.5f, 0.0f };
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_SCANLINES, &p);
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_SCANLINES, &p);
    v2d_flush();
    CHECK(v2d_batch_error(&tb) == 1);
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_VIGNETTE, &p);
    v2d_flush();
    CHECK(v2d_batch_error(&tb) == 1);

    static uint8_t tiny_vmem[16];
    v2d_batch_init(&tb, tiny_vmem, sizeof(tiny_vmem), s_cmem, sizeof(s_cmem), 960, 544);
    v2d__draw_set_batch(&tb);
    v2d_effect_draw(k_tex, k_src, k_dst, V2D_EFFECT_SCANLINES, &p);
    v2d_flush();
    CHECK(v2d_batch_error(&tb) == 1);
    v2d__draw_set_batch(NULL);
}

int main(void)
{
    test_none_matches_draw_texture_pro();
    test_effect_quad_fields();
    test_params_and_clamp();
    test_flip_geometry();
    test_blend_and_order();
    test_validation_warnings();
    test_batch_error_path();
    if (s_failures) {
        fprintf(stderr, "test_effect: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_effect: ok\n");
    return 0;
}
