#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raylib.h"
#include "v2d_batch.h"
#include "v2d_draw.h"
#include "v2d_vertex.h"

static int s_failures;
static uint8_t s_vmem[256 * 1024];
static uint8_t s_cmem[8192];
static V2dBatch s_batch;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static void reset_batch(void)
{
    v2d_batch_init(&s_batch, s_vmem, sizeof(s_vmem), s_cmem, sizeof(s_cmem), 960, 544);
    v2d__draw_set_batch(&s_batch);
}

static void flush_commands(void)
{
    v2d_batch_flush(&s_batch);
}

static const V2dVertex *verts(void)
{
    return (const V2dVertex *)s_vmem;
}

static uint32_t vertex_total(void)
{
    return v2d_ring_used(&s_batch.vertex_ring) / V2D_VERTEX_STRIDE;
}

static int near_px(int16_t sub, float px)
{
    float v = (float)sub / 16.0f;
    float d = v - px;
    if (d < 0) d = -d;
    return d <= 0.1f;
}

static void bounds(const V2dVertex *v, uint32_t n, float *minx, float *miny, float *maxx,
                   float *maxy)
{
    *minx = *miny = 1e9f;
    *maxx = *maxy = -1e9f;
    for (uint32_t i = 0; i < n; i++) {
        float x = (float)v[i].x / 16.0f;
        float y = (float)v[i].y / 16.0f;
        if (x < *minx) *minx = x;
        if (y < *miny) *miny = y;
        if (x > *maxx) *maxx = x;
        if (y > *maxy) *maxy = y;
    }
}

int main(void)
{
    float minx, miny, maxx, maxy;

    /* No active batch: drawing is a safe no-op. */
    v2d__draw_set_batch(NULL);
    DrawRectangle(0, 0, 10, 10, RED);
    DrawCircle(0, 0, 10, RED);
    BeginScissorMode(0, 0, 10, 10);
    EndScissorMode();
    EndMode2D();

    reset_batch();
    DrawPixel(10, 20, WHITE);
    flush_commands();
    CHECK(v2d_batch_command_count(&s_batch) == 1u);
    CHECK(verts()[0].x == (int16_t)(10 * 16));
    CHECK(verts()[0].y == (int16_t)(20 * 16));
    CHECK(verts()[3].x == (int16_t)(11 * 16));
    CHECK(verts()[3].y == (int16_t)(21 * 16));

    reset_batch();
    DrawRectangle(10, 20, 100, 50, (Color){ 255, 128, 64, 255 });
    flush_commands();
    CHECK(v2d_batch_command_count(&s_batch) == 1u);
    CHECK(vertex_total() == 4u);
    bounds(verts(), 4, &minx, &miny, &maxx, &maxy);
    CHECK(minx == 10.0f && miny == 20.0f && maxx == 110.0f && maxy == 70.0f);
    CHECK(verts()[0].r == 255 && verts()[0].g == 128 && verts()[0].b == 64 && verts()[0].a == 255);

    reset_batch();
    DrawRectangleGradientEx((Rectangle){ 0, 0, 100, 50 }, (Color){ 255, 0, 0, 255 },
                            (Color){ 0, 255, 0, 255 }, (Color){ 0, 0, 255, 255 },
                            (Color){ 255, 255, 0, 255 });
    flush_commands();
    const V2dVertex *gv = verts();
    CHECK(gv[0].r == 255 && gv[0].g == 0 && gv[0].b == 0);       /* TL col1 */
    CHECK(gv[1].r == 255 && gv[1].g == 255 && gv[1].b == 0);     /* TR col4 */
    CHECK(gv[2].r == 0 && gv[2].g == 255 && gv[2].b == 0);       /* BL col2 */
    CHECK(gv[3].r == 0 && gv[3].g == 0 && gv[3].b == 255);       /* BR col3 */

    reset_batch();
    DrawRectangleGradientH(0, 0, 10, 10, (Color){ 255, 0, 0, 255 }, (Color){ 0, 0, 255, 255 });
    flush_commands();
    gv = verts();
    CHECK(gv[0].r == 255 && gv[0].b == 0);
    CHECK(gv[1].r == 0 && gv[1].b == 255);
    CHECK(gv[2].r == 255 && gv[2].b == 0);
    CHECK(gv[3].r == 0 && gv[3].b == 255);

    reset_batch();
    DrawRectanglePro((Rectangle){ 0, 0, 10, 20 }, (Vector2){ 0, 0 }, 90.0f, WHITE);
    flush_commands();
    bounds(verts(), 4, &minx, &miny, &maxx, &maxy);
    CHECK(fabsf(minx - (-20.0f)) < 0.2f);
    CHECK(fabsf(maxx - 0.0f) < 0.2f);
    CHECK(fabsf(miny - 0.0f) < 0.2f);
    CHECK(fabsf(maxy - 10.0f) < 0.2f);

    reset_batch();
    DrawRectangleLinesEx((Rectangle){ 10, 10, 100, 50 }, 2.0f, WHITE);
    flush_commands();
    CHECK(v2d_batch_command_count(&s_batch) == 1u);
    CHECK(vertex_total() == 16u);
    bounds(verts(), 16, &minx, &miny, &maxx, &maxy);
    CHECK(minx == 10.0f && miny == 10.0f && maxx == 110.0f && maxy == 60.0f);

    reset_batch();
    DrawLineEx((Vector2){ 0, 0 }, (Vector2){ 100, 0 }, 4.0f, WHITE);
    flush_commands();
    bounds(verts(), 4, &minx, &miny, &maxx, &maxy);
    CHECK(fabsf(minx - 0.0f) < 0.1f);
    CHECK(fabsf(maxx - 100.0f) < 0.1f);
    CHECK(fabsf(miny - (-2.0f)) < 0.1f);
    CHECK(fabsf(maxy - 2.0f) < 0.1f);

    reset_batch();
    DrawLineStrip((Vector2[]){{ 0, 0 }, { 10, 0 }, { 10, 10 }}, 3, WHITE);
    flush_commands();
    CHECK(vertex_total() == 8u); /* two 1px lines merged into one run */

    reset_batch();
    DrawTriangle((Vector2){ 0, 0 }, (Vector2){ 10, 0 }, (Vector2){ 0, 10 }, WHITE);
    flush_commands();
    CHECK(vertex_total() == 4u);
    const V2dVertex *tv = verts();
    CHECK(tv[3].x == tv[2].x && tv[3].y == tv[2].y);
    bounds(tv, 4, &minx, &miny, &maxx, &maxy);
    CHECK(minx == 0.0f && miny == 0.0f && maxx == 10.0f && maxy == 10.0f);

    reset_batch();
    DrawTriangleFan((Vector2[]){{ 10, 10 }, { 20, 10 }, { 20, 20 }, { 10, 20 }}, 4, WHITE);
    flush_commands();
    CHECK(vertex_total() == 8u);
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 2u);

    reset_batch();
    DrawTriangleStrip((Vector2[]){{ 0, 0 }, { 10, 0 }, { 0, 10 }, { 10, 10 }}, 4, WHITE);
    flush_commands();
    CHECK(vertex_total() == 8u);

    reset_batch();
    DrawPoly((Vector2){ 100, 100 }, 6, 40, 0.0f, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 6u);
    bounds(verts(), vertex_total(), &minx, &miny, &maxx, &maxy);
    CHECK(fabsf(minx - 60.0f) < 0.5f && fabsf(maxx - 140.0f) < 0.5f);
    CHECK(fabsf(miny - 65.36f) < 0.5f && fabsf(maxy - 134.64f) < 0.5f);

    reset_batch();
    DrawCircleV((Vector2){ 100, 100 }, 40.0f, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 36u);
    bounds(verts(), vertex_total(), &minx, &miny, &maxx, &maxy);
    CHECK(minx >= 59.0f && maxx <= 141.0f && miny >= 59.0f && maxy <= 141.0f);

    reset_batch();
    DrawCircleGradient((Vector2){ 100, 100 }, 40.0f, RED, BLUE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 36u);
    CHECK(verts()[0].r == 230 && verts()[1].r == 0 && verts()[1].b == 241);

    reset_batch();
    DrawRing((Vector2){ 100, 100 }, 20.0f, 40.0f, 0.0f, 360.0f, 12, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 12u);
    bounds(verts(), vertex_total(), &minx, &miny, &maxx, &maxy);
    CHECK(fabsf(minx - 60.0f) < 0.5f && fabsf(maxx - 140.0f) < 0.5f);

    reset_batch();
    DrawEllipseV((Vector2){ 100, 100 }, 40.0f, 20.0f, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 36u);
    bounds(verts(), vertex_total(), &minx, &miny, &maxx, &maxy);
    CHECK(minx >= 59.0f && maxx <= 141.0f && miny >= 79.0f && maxy <= 121.0f);

    /* Exercise line/outline variants (vertex counts and no errors). */
    reset_batch();
    DrawPixelV((Vector2){ 1, 1 }, WHITE);
    DrawLine(0, 0, 10, 10, WHITE);
    DrawLineV((Vector2){ 0, 0 }, (Vector2){ 5, 5 }, WHITE);
    DrawRectangle(0, 0, 10, 10, WHITE);
    DrawRectangleRec((Rectangle){ 0, 0, 10, 10 }, WHITE);
    DrawRectangleLines(0, 0, 10, 10, WHITE);
    DrawTriangleLines((Vector2){ 0, 0 }, (Vector2){ 10, 0 }, (Vector2){ 0, 10 }, WHITE);
    DrawTriangleLinesEx((Vector2){ 0, 0 }, (Vector2){ 10, 0 }, (Vector2){ 0, 10 }, 2.0f, WHITE);
    DrawPolyLines((Vector2){ 50, 50 }, 5, 20, 0, WHITE);
    DrawPolyLinesEx((Vector2){ 50, 50 }, 5, 20, 0, 4, WHITE);
    DrawCircleLines(50, 50, 20, WHITE);
    DrawCircleLinesV((Vector2){ 50, 50 }, 20, WHITE);
    DrawCircleLinesEx((Vector2){ 50, 50 }, 20, 3, WHITE);
    DrawCircleSector((Vector2){ 50, 50 }, 20, 0, 90, 8, WHITE);
    DrawCircleSectorLines((Vector2){ 50, 50 }, 20, 0, 90, 8, WHITE);
    DrawCircleSectorLinesEx((Vector2){ 50, 50 }, 20, 0, 90, 8, 3, WHITE);
    DrawEllipse(50, 50, 20, 10, WHITE);
    DrawEllipseLines(50, 50, 20, 10, WHITE);
    DrawEllipseLinesV((Vector2){ 50, 50 }, 20, 10, WHITE);
    DrawEllipseLinesEx((Vector2){ 50, 50 }, 20, 10, 3, WHITE);
    DrawRingLines((Vector2){ 50, 50 }, 10, 20, 0, 360, 12, WHITE);
    DrawRingLinesEx((Vector2){ 50, 50 }, 10, 20, 0, 360, 12, 2, WHITE);
    DrawTriangleGradient((Vector2){ 0, 0 }, (Vector2){ 10, 0 }, (Vector2){ 0, 10 }, RED, GREEN,
                         BLUE);
    flush_commands();
    CHECK(v2d_batch_error(&s_batch) == 0);
    CHECK(vertex_total() > 0u);
    CHECK(v2d_batch_command_count(&s_batch) > 0u);

    /* raylib 6.2 outline semantics: negative thick expands, large thick fills. */
    reset_batch();
    DrawTriangleLinesEx((Vector2){ 0, 0 }, (Vector2){ 10, 0 }, (Vector2){ 0, 10 }, 2.0f, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 3u);
    bounds(verts(), vertex_total(), &minx, &miny, &maxx, &maxy);
    CHECK(minx == 0.0f && maxx == 10.0f && maxy == 10.0f);

    reset_batch();
    DrawTriangleLinesEx((Vector2){ 0, 0 }, (Vector2){ 10, 0 }, (Vector2){ 0, 10 }, 100.0f, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 1u); /* filled triangle fallback */

    reset_batch();
    DrawTriangleLinesEx((Vector2){ 0, 0 }, (Vector2){ 10, 0 }, (Vector2){ 0, 10 }, -1.0f, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 3u);
    bounds(verts(), vertex_total(), &minx, &miny, &maxx, &maxy);
    CHECK(minx < 0.0f && maxy > 10.0f); /* negative thick grows outward */

    reset_batch();
    DrawCircleSectorLinesEx((Vector2){ 50, 50 }, 20, 0, 90, 8, 3, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 10u); /* 8 arc + 2 caps */
    reset_batch();
    DrawCircleSectorLinesEx((Vector2){ 50, 50 }, 20, 0, 90, 8, 25, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 8u); /* filled-sector fallback */
    reset_batch();
    DrawCircleSectorLinesEx((Vector2){ 50, 50 }, 20, 0, 90, 8, -3, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 10u);
    bounds(verts(), vertex_total(), &minx, &miny, &maxx, &maxy);
    CHECK(maxx > 70.0f);

    reset_batch();
    DrawRingLinesEx((Vector2){ 50, 50 }, 10, 20, 0, 90, 8, 2, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 18u); /* 2 bands x 8 + 2 caps */
    reset_batch();
    DrawRingLinesEx((Vector2){ 50, 50 }, 10, 20, 0, 90, 8, 6, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 8u); /* filled ring fallback */
    reset_batch();
    DrawRingLinesEx((Vector2){ 50, 50 }, 10, 20, 0, 90, 8, -2, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 18u);
    bounds(verts(), vertex_total(), &minx, &miny, &maxx, &maxy);
    CHECK(maxx > 70.0f);
    reset_batch();
    DrawRingLinesEx((Vector2){ 50, 50 }, 0, 20, 0, 90, 8, -2, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 10u); /* sector outline fallback */

    reset_batch();
    DrawEllipseLinesEx((Vector2){ 50, 50 }, 20, 10, 3, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 36u);
    reset_batch();
    DrawEllipseLinesEx((Vector2){ 50, 50 }, 20, 10, 50, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 36u); /* filled ellipse fallback */
    reset_batch();
    DrawEllipseLinesEx((Vector2){ 50, 50 }, 20, 10, -3, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 36u);
    bounds(verts(), vertex_total(), &minx, &miny, &maxx, &maxy);
    CHECK(maxx > 70.0f && maxy > 60.0f);

    reset_batch();
    DrawCircleLinesEx((Vector2){ 50, 50 }, 20, -3, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 36u);
    bounds(verts(), vertex_total(), &minx, &miny, &maxx, &maxy);
    CHECK(maxx > 70.0f);

    reset_batch();
    DrawRingLines((Vector2){ 50, 50 }, 0, 20, 0, 90, 8, WHITE);
    flush_commands();
    CHECK(v2d_batch_commands(&s_batch)[0].quad_count == 10u); /* sector lines fallback */

    /* Camera transform applied at record time. */
    reset_batch();
    v2d_batch_set_camera(&s_batch, 100.0f, 200.0f, 0.0f, 0.0f, 0.0f, 2.0f);
    DrawRectangle(0, 0, 10, 10, WHITE);
    flush_commands();
    bounds(verts(), 4, &minx, &miny, &maxx, &maxy);
    CHECK(minx == 100.0f && miny == 200.0f && maxx == 120.0f && maxy == 220.0f);

    Vector2 ws = GetWorldToScreen2D((Vector2){ 20, 30 }, (Camera2D){
        .offset = { 480, 272 }, .target = { 10, 20 }, .rotation = 90.0f, .zoom = 2.0f });
    CHECK(fabsf(ws.x - 460.0f) < 0.01f && fabsf(ws.y - 292.0f) < 0.01f);
    Vector2 sw = GetScreenToWorld2D(ws, (Camera2D){
        .offset = { 480, 272 }, .target = { 10, 20 }, .rotation = 90.0f, .zoom = 2.0f });
    CHECK(fabsf(sw.x - 20.0f) < 0.01f && fabsf(sw.y - 30.0f) < 0.01f);
    Vector2 z0 = GetWorldToScreen2D((Vector2){ 20, 30 }, (Camera2D){
        .offset = { 480, 272 }, .target = { 10, 20 }, .rotation = 0.0f, .zoom = 0.0f });
    CHECK(z0.x == 480.0f && z0.y == 272.0f); /* raw zoom, no clamp */

    reset_batch();
    Camera2D cam = { .offset = { 480, 272 }, .target = { 10, 20 }, .rotation = 90.0f, .zoom = 2.0f };
    BeginMode2D(cam);
    DrawPixelV((Vector2){ 20, 30 }, WHITE);
    EndMode2D();
    flush_commands();
    CHECK(near_px(verts()[0].x, 460.0f));
    CHECK(near_px(verts()[0].y, 292.0f));

    /* Scissor command ordering and same-rect suppression. */
    reset_batch();
    DrawRectangle(0, 0, 10, 10, WHITE);
    BeginScissorMode(200, 100, 300, 200);
    DrawRectangle(0, 0, 10, 10, WHITE);
    EndScissorMode();
    DrawRectangle(0, 0, 10, 10, WHITE);
    flush_commands();
    CHECK(v2d_batch_command_count(&s_batch) == 5u);
    const V2dDrawCmd *cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].kind == V2D_CMD_RUN);
    CHECK(cmd[1].kind == V2D_CMD_SCISSOR_SET);
    CHECK(cmd[1].u.scissor[0] == 200 && cmd[1].u.scissor[1] == 100);
    CHECK(cmd[1].u.scissor[2] == 300 && cmd[1].u.scissor[3] == 200);
    CHECK(cmd[1].first_vertex == 4u);
    CHECK(cmd[1].vertex_count == 8u);
    CHECK(cmd[2].kind == V2D_CMD_RUN);
    CHECK(cmd[3].kind == V2D_CMD_SCISSOR_OFF);
    CHECK(cmd[4].kind == V2D_CMD_RUN);

    reset_batch();
    BeginScissorMode(0, 0, 100, 100);
    BeginScissorMode(0, 0, 100, 100);
    EndScissorMode();
    EndScissorMode();
    flush_commands();
    CHECK(v2d_batch_command_count(&s_batch) == 2u);
    cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].kind == V2D_CMD_SCISSOR_SET);
    CHECK(cmd[1].kind == V2D_CMD_SCISSOR_OFF);

    reset_batch();
    BeginScissorMode(-50, -50, 100, 100); /* clamps to 0,0,50,50 */
    flush_commands();
    cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].u.scissor[0] == 0 && cmd[0].u.scissor[1] == 0);
    CHECK(cmd[0].u.scissor[2] == 50 && cmd[0].u.scissor[3] == 50);

    if (s_failures) {
        fprintf(stderr, "test_shapes: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_shapes: ok\n");
    return 0;
}
