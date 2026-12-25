#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raylib.h"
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

static uint8_t g_vmem[256 * 1024];
static uint8_t g_cmem[16 * 1024];
static V2dBatch g_batch;

static const Texture2D k_tex = { 7u, 100, 50, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
static const Texture2D k_tex2 = { 9u, 64, 64, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };

static void setup(void)
{
    v2d_batch_init(&g_batch, g_vmem, sizeof(g_vmem), g_cmem, sizeof(g_cmem), 960, 544);
    v2d__draw_set_batch(&g_batch);
}

static uint32_t cmd_count(void)
{
    v2d_batch_flush(&g_batch);
    return v2d_batch_command_count(&g_batch);
}

static int near(float a, float b)
{
    return fabsf(a - b) < 0.08f;
}

static int uv_eq(uint16_t bits, float value)
{
    return bits == v2d_f16_from_float(value);
}

static const V2dVertex *verts(void)
{
    return (const V2dVertex *)g_vmem;
}

static void test_basic_draw(void)
{
    setup();
    DrawTexture(k_tex, 10, 20, WHITE);
    CHECK(cmd_count() == 1u);
    const V2dDrawCmd *c = v2d_batch_commands(&g_batch);
    CHECK(c[0].kind == V2D_CMD_RUN && c[0].program == V2D_PROG_RGBA &&
          c[0].blend == V2D_BLEND_NORMAL);
    CHECK(c[0].u.run.texture == 7u);
    CHECK(c[0].quad_count == 1u && c[0].vertex_count == 4u);
    const V2dVertex *v = verts();
    CHECK(near(v[0].x / 16.0f, 10) && near(v[0].y / 16.0f, 20));
    CHECK(near(v[1].x / 16.0f, 110) && near(v[1].y / 16.0f, 20));
    CHECK(near(v[2].x / 16.0f, 10) && near(v[2].y / 16.0f, 70));
    CHECK(near(v[3].x / 16.0f, 110) && near(v[3].y / 16.0f, 70));
    CHECK(uv_eq(v[0].u, 0.0f) && uv_eq(v[0].v, 0.0f));
    CHECK(uv_eq(v[1].u, 1.0f) && uv_eq(v[1].v, 0.0f));
    CHECK(uv_eq(v[2].u, 0.0f) && uv_eq(v[2].v, 1.0f));
    CHECK(uv_eq(v[3].u, 1.0f) && uv_eq(v[3].v, 1.0f));
    CHECK(v[0].r == 255 && v[0].g == 255 && v[0].b == 255 && v[0].a == 255);
    v2d__draw_set_batch(NULL);
}

static void test_rec_and_flip(void)
{
    setup();
    DrawTextureRec(k_tex, (Rectangle){ 25.0f, 10.0f, 50.0f, 20.0f }, (Vector2){ 5.0f, 6.0f }, WHITE);
    CHECK(cmd_count() == 1u);
    const V2dVertex *v = verts();
    CHECK(near(v[0].x / 16.0f, 5) && near(v[1].x / 16.0f, 55));
    CHECK(near(v[2].y / 16.0f, 26));
    CHECK(uv_eq(v[0].u, 0.25f) && uv_eq(v[0].v, 0.2f));
    CHECK(uv_eq(v[3].u, 0.75f) && uv_eq(v[3].v, 0.6f));

    setup();
    DrawTextureRec(k_tex, (Rectangle){ 50.0f, 10.0f, -50.0f, 20.0f }, (Vector2){ 0.0f, 0.0f }, WHITE);
    CHECK(cmd_count() == 1u);
    v = verts();
    CHECK(uv_eq(v[0].u, 1.0f) && uv_eq(v[1].u, 0.5f));
    CHECK(near(v[1].x / 16.0f, 50));

    setup();
    DrawTextureRec(k_tex, (Rectangle){ 0.0f, 30.0f, 50.0f, -20.0f }, (Vector2){ 0.0f, 0.0f }, WHITE);
    CHECK(cmd_count() == 1u);
    v = verts();
    CHECK(uv_eq(v[0].v, 1.0f) && uv_eq(v[2].v, 0.6f));
    CHECK(near(v[0].y / 16.0f, 0) && near(v[2].y / 16.0f, 20));
    v2d__draw_set_batch(NULL);
}

static void test_ex_and_rotation(void)
{
    setup();
    DrawTextureEx(k_tex, (Vector2){ 5.0f, 6.0f }, 0.0f, 2.0f, (Color){ 255, 128, 0, 255 });
    CHECK(cmd_count() == 1u);
    const V2dVertex *v = verts();
    CHECK(near(v[0].x / 16.0f, 5) && near(v[3].x / 16.0f, 205));
    CHECK(near(v[3].y / 16.0f, 106));
    CHECK(v[0].r == 255 && v[0].g == 128 && v[0].b == 0 && v[0].a == 255);

    /* 90 degree rotation around origin (0,0): (w,0) -> (0,w), (0,h) -> (-h,0). */
    setup();
    Rectangle src = { 0.0f, 0.0f, 100.0f, 50.0f };
    Rectangle dest = { 0.0f, 0.0f, 100.0f, 50.0f };
    DrawTexturePro(k_tex, src, dest, (Vector2){ 0.0f, 0.0f }, 90.0f, WHITE);
    CHECK(cmd_count() == 1u);
    v = verts();
    CHECK(near(v[0].x / 16.0f, 0) && near(v[0].y / 16.0f, 0));
    CHECK(near(v[1].x / 16.0f, 0) && near(v[1].y / 16.0f, 100));
    CHECK(near(v[2].x / 16.0f, -50) && near(v[2].y / 16.0f, 0));
    CHECK(near(v[3].x / 16.0f, -50) && near(v[3].y / 16.0f, 100));

    /* Rotation with origin offset. */
    setup();
    dest = (Rectangle){ 100.0f, 100.0f, 40.0f, 20.0f };
    DrawTexturePro(k_tex, src, dest, (Vector2){ 20.0f, 10.0f }, 90.0f, WHITE);
    CHECK(cmd_count() == 1u);
    v = verts();
    CHECK(near(v[0].x / 16.0f, 110) && near(v[0].y / 16.0f, 80));
    v2d__draw_set_batch(NULL);
}

static void test_batching_and_camera(void)
{
    setup();
    DrawTexture(k_tex, 0, 0, WHITE);
    DrawTexture(k_tex, 10, 0, WHITE);
    CHECK(cmd_count() == 1u);
    CHECK(v2d_batch_commands(&g_batch)[0].quad_count == 2u);

    setup();
    DrawTexture(k_tex, 0, 0, WHITE);
    DrawTexture(k_tex2, 10, 0, WHITE);
    DrawTexture(k_tex, 20, 0, WHITE);
    CHECK(cmd_count() == 3u);
    const V2dDrawCmd *c = v2d_batch_commands(&g_batch);
    CHECK(c[0].u.run.texture == 7u && c[1].u.run.texture == 9u && c[2].u.run.texture == 7u);

    setup();
    DrawTexture(k_tex, 0, 0, WHITE);
    DrawRectangle(0, 0, 10, 10, RED);
    DrawTexture(k_tex, 20, 0, WHITE);
    CHECK(cmd_count() == 3u);
    c = v2d_batch_commands(&g_batch);
    CHECK(c[0].program == V2D_PROG_RGBA && c[1].program == V2D_PROG_SOLID &&
          c[2].program == V2D_PROG_RGBA);
    CHECK(c[1].u.run.texture == 0u);

    /* Camera transform applies to sprites. */
    setup();
    Camera2D cam = { 0 };
    cam.offset = (Vector2){ 480.0f, 272.0f };
    cam.target = (Vector2){ 0.0f, 0.0f };
    cam.zoom = 2.0f;
    cam.rotation = 0.0f;
    BeginMode2D(cam);
    DrawTexture(k_tex, 0, 0, WHITE);
    EndMode2D();
    CHECK(cmd_count() == 1u);
    const V2dVertex *v = verts();
    CHECK(near(v[0].x / 16.0f, 480) && near(v[0].y / 16.0f, 272));
    CHECK(near(v[3].x / 16.0f, 680) && near(v[3].y / 16.0f, 372));

    /* Invalid textures are ignored. */
    setup();
    Texture2D bad = { 0u, 10, 10, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    DrawTexture(bad, 0, 0, WHITE);
    DrawTexture(k_tex, 0, 0, WHITE);
    DrawTextureRec(k_tex, (Rectangle){ 0, 0, 0, 0 }, (Vector2){ 0, 0 }, WHITE);
    v2d__draw_set_batch(NULL);
}

static void test_npatch(void)
{
    const Texture2D tex = { 11u, 48, 48, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    NPatchInfo info = { 0 };
    info.source = (Rectangle){ 0.0f, 0.0f, 48.0f, 48.0f };
    info.left = 16;
    info.top = 16;
    info.right = 16;
    info.bottom = 16;
    info.layout = NPATCH_NINE_PATCH;

    setup();
    DrawTextureNPatch(tex, info, (Rectangle){ 100.0f, 50.0f, 300.0f, 200.0f },
                      (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    CHECK(cmd_count() == 1u);
    const V2dDrawCmd *c = v2d_batch_commands(&g_batch);
    CHECK(c[0].program == V2D_PROG_RGBA && c[0].quad_count == 9u && c[0].vertex_count == 36u);
    const V2dVertex *v = verts();
    /* First quad: top-left corner stays 16x16 in dest space. */
    CHECK(near(v[0].x / 16.0f, 100) && near(v[0].y / 16.0f, 50));
    CHECK(near(v[3].x / 16.0f, 116) && near(v[3].y / 16.0f, 66));
    CHECK(uv_eq(v[0].u, 0.0f) && uv_eq(v[0].v, 0.0f));
    CHECK(uv_eq(v[3].u, 16.0f / 48.0f) && uv_eq(v[3].v, 16.0f / 48.0f));
    /* Second quad: top-center stretched between x=116 and x=384. */
    CHECK(near(v[4].x / 16.0f, 116) && near(v[5].x / 16.0f, 384));
    CHECK(uv_eq(v[4].u, 16.0f / 48.0f) && uv_eq(v[5].u, 32.0f / 48.0f));
    /* Last quad: bottom-right. */
    CHECK(near(v[32].x / 16.0f, 384) && near(v[32].y / 16.0f, 234));
    CHECK(near(v[35].x / 16.0f, 400) && near(v[35].y / 16.0f, 250));
    CHECK(uv_eq(v[35].u, 1.0f) && uv_eq(v[35].v, 1.0f));

    /* Dest smaller than borders: centre and middle row/column are skipped. */
    setup();
    DrawTextureNPatch(tex, info, (Rectangle){ 0.0f, 0.0f, 20.0f, 20.0f },
                      (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    CHECK(cmd_count() == 1u);
    c = v2d_batch_commands(&g_batch);
    CHECK(c[0].quad_count == 4u);
    v = verts();
    /* Borders scaled 16/32*20 = 10. */
    CHECK(near(v[3].x / 16.0f, 10) && near(v[3].y / 16.0f, 10));
    CHECK(near(v[4].x / 16.0f, 10) && near(v[5].x / 16.0f, 20));

    /* 3-patch vertical: 1x3 tiles. */
    setup();
    NPatchInfo vinfo = info;
    vinfo.layout = NPATCH_THREE_PATCH_VERTICAL;
    DrawTextureNPatch(tex, vinfo, (Rectangle){ 0.0f, 0.0f, 200.0f, 64.0f },
                      (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    CHECK(cmd_count() == 1u);
    c = v2d_batch_commands(&g_batch);
    CHECK(c[0].quad_count == 3u);
    v = verts();
    CHECK(near(v[0].x / 16.0f, 0) && near(v[1].x / 16.0f, 48));
    CHECK(near(v[3].y / 16.0f, 16));
    CHECK(uv_eq(v[3].v, 16.0f / 48.0f));

    /* 3-patch horizontal: 3x1 tiles. */
    setup();
    NPatchInfo hinfo = info;
    hinfo.layout = NPATCH_THREE_PATCH_HORIZONTAL;
    DrawTextureNPatch(tex, hinfo, (Rectangle){ 0.0f, 0.0f, 96.0f, 100.0f },
                      (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    CHECK(cmd_count() == 1u);
    c = v2d_batch_commands(&g_batch);
    CHECK(c[0].quad_count == 3u);
    v = verts();
    CHECK(near(v[0].x / 16.0f, 0) && near(v[3].x / 16.0f, 16));
    CHECK(near(v[2].y / 16.0f, 48)); /* patchHeight = source.height */
    CHECK(uv_eq(v[1].u, 16.0f / 48.0f));
    v2d__draw_set_batch(NULL);
}

static void test_accessors(void)
{
    CHECK(GetTextureWidth(k_tex) == 100);
    CHECK(GetTextureHeight(k_tex) == 50);
}

int main(void)
{
    test_basic_draw();
    test_rec_and_flip();
    test_ex_and_rotation();
    test_batching_and_camera();
    test_npatch();
    test_accessors();
    if (s_failures) {
        fprintf(stderr, "test_sprites: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_sprites: ok\n");
    return 0;
}
