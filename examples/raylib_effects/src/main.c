#include <raylib.h>
#include <v2d.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/kernel/processmgr.h>

unsigned int _newlib_heap_size_user = 64u * 1024u * 1024u;
const unsigned int sceUserMainThreadStackSize = 1u * 1024u * 1024u;

#define FX_W 960
#define FX_H 544

#ifndef FX_CHAIN_ONLY
#define FX_CHAIN_ONLY 0
#endif
#ifndef FX_V21_ONLY
#define FX_V21_ONLY 0
#endif

static int g_pass;
static int g_fail;

static void check(const char *name, int ok)
{
    if (ok) {
        g_pass++;
        TraceLog(LOG_INFO, "FX PASS %s", name);
    } else {
        g_fail++;
        TraceLog(LOG_ERROR, "FX FAIL %s", name);
    }
}

enum {
    P_CENTER = 0,
    P_EVEN,
    P_ODD,
    P_CORNER,
    P_REDBAR,
    P_SPLIT,
    P_PIX_A,
    P_PIX_B,
    P_PIX_PREV,
    P_PIX_LINE,
    P_COUNT
};

static const int k_probe_x[P_COUNT] = { 480, 480, 480, 8,   80,  480, 98,  110, 90,  104 };
static const int k_probe_y[P_COUNT] = { 272, 250, 251, 536, 60,  390, 196, 196, 196, 196 };

static const Color C_RED = { 255, 0, 0, 255 };
static const Color C_GREEN = { 0, 255, 0, 255 };
static const Color C_BLUE = { 0, 0, 255, 255 };
static const Color C_YELLOW = { 255, 255, 0, 255 };
static const Color C_CYAN = { 0, 255, 255, 255 };
static const Color C_MAGENTA = { 255, 0, 255, 255 };
static const Color C_GRAY = { 128, 128, 128, 255 };
static const Color C_BG = { 64, 96, 128, 255 };
static const Color C_GRID = { 180, 180, 180, 255 };

static Color s_ref[P_COUNT];

static int near_color(Color a, Color b, int tol)
{
    return abs((int)a.r - (int)b.r) <= tol && abs((int)a.g - (int)b.g) <= tol &&
           abs((int)a.b - (int)b.b) <= tol;
}

static int near_all_ref(const Color cur[P_COUNT], int tol)
{
    for (int i = 0; i < P_COUNT; i++) {
        if (!near_color(cur[i], s_ref[i], tol)) return 0;
    }
    return 1;
}

static Color probe_at(const Image *img, int index)
{
    return GetImageColor(*img, k_probe_x[index], k_probe_y[index]);
}

static uint32_t hash_image(const Image *img)
{
    if (!img || !img->data) return 0u;
    const unsigned char *p = (const unsigned char *)img->data;
    size_t n = (size_t)img->width * (size_t)img->height * 4u;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static void draw_scene_rt(RenderTexture2D rt, int marker_x)
{
    BeginTextureMode(rt);
    ClearBackground(C_BG);

    for (int x = 0; x < FX_W; x += 64) DrawRectangle(x, 0, 2, FX_H, C_GRID);
    for (int y = 0; y < FX_H; y += 64) DrawRectangle(0, y, FX_W, 2, C_GRID);

    DrawRectangle(0, 0, 160, 120, C_RED);
    DrawRectangle(160, 0, 160, 120, C_GREEN);
    DrawRectangle(320, 0, 160, 120, C_BLUE);
    DrawRectangle(480, 0, 160, 120, C_YELLOW);
    DrawRectangle(640, 0, 160, 120, C_CYAN);
    DrawRectangle(800, 0, 160, 120, C_MAGENTA);

    DrawRectangle(440, 240, 80, 64, C_GRAY);
    DrawRectangle(104, 184, 2, 32, WHITE);

    DrawRectangle(420, 360, 60, 60, C_RED);
    DrawRectangle(480, 360, 60, 60, C_GREEN);

    DrawRectangleGradientH(20, 320, 360, 80, C_RED, C_BLUE);

    DrawText("V2D EFFECTS", 20, 132, 24, WHITE);
    DrawText("NATIVE GXM 2D", 20, 160, 16, C_YELLOW);

    DrawCircle(marker_x, 510, 10, C_YELLOW);
    EndTextureMode();
}

static void draw_scene_rt_to(RenderTexture2D rt)
{
    BeginTextureMode(rt);
    ClearBackground((Color){ 200, 80, 40, 255 });
    EndTextureMode();
}

static Image v21_transition_frame(RenderTexture2D rt, RenderTexture2D rt_to, Rectangle src,
                                  Rectangle dst, V2dTransition kind, float progress,
                                  const char *shot_name)
{
    BeginDrawing();
    draw_scene_rt(rt, 200);
    draw_scene_rt_to(rt_to);
    ClearBackground(BLACK);
    V2dTransitionParams tp = { progress, 0.0f };
    v2d_transition_draw(rt.texture, rt_to.texture, src, dst, kind, &tp);
    EndDrawing();
    if (shot_name) TakeScreenshot(shot_name);
    return LoadImageFromScreen();
}

static Image v21_grade_frame(RenderTexture2D rt, Rectangle src, Rectangle dst,
                             const V2dGradeParams *gp, const char *shot_name)
{
    BeginDrawing();
    draw_scene_rt(rt, 200);
    ClearBackground(BLACK);
    v2d_grade_draw(rt.texture, src, dst, gp);
    EndDrawing();
    if (shot_name) TakeScreenshot(shot_name);
    return LoadImageFromScreen();
}

static void run_v21_checks(RenderTexture2D rt, RenderTexture2D rt_to, Rectangle src, Rectangle dst)
{
    const Color C_TO = { 200, 80, 40, 255 };
    const int lx = 240, rx = 720;
    const int ty = 150, by = 500;

    /* FADE 0 -> 1 with midpoint blend. */
    Image im = v21_transition_frame(rt, rt_to, src, dst, V2D_TRANSITION_FADE, 0.0f, NULL);
    if (im.data) {
        Color c = GetImageColor(im, k_probe_x[P_CENTER], k_probe_y[P_CENTER]);
        check("transition_fade_start", near_color(c, C_GRAY, 3));
        UnloadImage(im);
    } else check("transition_fade_start", 0);
    im = v21_transition_frame(rt, rt_to, src, dst, V2D_TRANSITION_FADE, 0.5f,
                              "fx_transition_fade.png");
    if (im.data) {
        Color c = GetImageColor(im, k_probe_x[P_CENTER], k_probe_y[P_CENTER]);
        check("transition_fade_mid", abs((int)c.r - 164) <= 6 && abs((int)c.g - 104) <= 6 &&
                                         abs((int)c.b - 84) <= 6);
        UnloadImage(im);
    } else check("transition_fade_mid", 0);
    im = v21_transition_frame(rt, rt_to, src, dst, V2D_TRANSITION_FADE, 1.0f, NULL);
    if (im.data) {
        Color c = GetImageColor(im, k_probe_x[P_CENTER], k_probe_y[P_CENTER]);
        check("transition_fade_end", near_color(c, C_TO, 3));
        UnloadImage(im);
    } else check("transition_fade_end", 0);

    /* DISSOLVE deterministic start/mid/end. */
    im = v21_transition_frame(rt, rt_to, src, dst, V2D_TRANSITION_DISSOLVE, 0.0f, NULL);
    if (im.data) {
        Color c = GetImageColor(im, k_probe_x[P_CENTER], k_probe_y[P_CENTER]);
        check("transition_dissolve_start", near_color(c, C_GRAY, 3));
        UnloadImage(im);
    } else check("transition_dissolve_start", 0);
    im = v21_transition_frame(rt, rt_to, src, dst, V2D_TRANSITION_DISSOLVE, 0.5f,
                              "fx_transition_dissolve.png");
    if (im.data) {
        int to_count = 0, total = 0;
        for (int y = 0; y < FX_H; y += 8) {
            for (int x = 0; x < FX_W; x += 8) {
                Color c = GetImageColor(im, x, y);
                total++;
                if (near_color(c, C_TO, 12)) to_count++;
            }
        }
        TraceLog(LOG_INFO, "FX v21 dissolve mid to=%d total=%d", to_count, total);
        check("transition_dissolve_mid", to_count > total / 10 && to_count < total * 9 / 10);
        UnloadImage(im);
    } else check("transition_dissolve_mid", 0);
    im = v21_transition_frame(rt, rt_to, src, dst, V2D_TRANSITION_DISSOLVE, 1.0f, NULL);
    if (im.data) {
        Color c = GetImageColor(im, k_probe_x[P_CENTER], k_probe_y[P_CENTER]);
        check("transition_dissolve_end", near_color(c, C_TO, 3));
        UnloadImage(im);
    } else check("transition_dissolve_end", 0);

    /* Directional wipes at progress 0.5 (settled frame, no edge probes). */
    im = v21_transition_frame(rt, rt_to, src, dst, V2D_TRANSITION_WIPE_LEFT, 0.5f,
                              "fx_transition_wipe.png");
    if (im.data) {
        Color cl = GetImageColor(im, lx, 300);
        Color cr = GetImageColor(im, rx, 300);
        check("transition_wipe_left_mid", near_color(cl, C_TO, 5) && near_color(cr, C_BG, 5));
        UnloadImage(im);
    } else check("transition_wipe_left_mid", 0);
    im = v21_transition_frame(rt, rt_to, src, dst, V2D_TRANSITION_WIPE_RIGHT, 0.5f, NULL);
    if (im.data) {
        Color cl = GetImageColor(im, lx, 300);
        Color cr = GetImageColor(im, rx, 300);
        check("transition_wipe_right_mid", near_color(cl, C_BG, 5) && near_color(cr, C_TO, 5));
        UnloadImage(im);
    } else check("transition_wipe_right_mid", 0);
    im = v21_transition_frame(rt, rt_to, src, dst, V2D_TRANSITION_WIPE_UP, 0.5f, NULL);
    if (im.data) {
        Color ct = GetImageColor(im, rx, ty);
        Color cb = GetImageColor(im, rx, by);
        check("transition_wipe_up_mid", near_color(ct, C_TO, 5) && near_color(cb, C_BG, 5));
        UnloadImage(im);
    } else check("transition_wipe_up_mid", 0);
    im = v21_transition_frame(rt, rt_to, src, dst, V2D_TRANSITION_WIPE_DOWN, 0.5f, NULL);
    if (im.data) {
        Color ct = GetImageColor(im, rx, ty);
        Color cb = GetImageColor(im, rx, by);
        check("transition_wipe_down_mid", near_color(ct, C_BG, 5) && near_color(cb, C_TO, 5));
        UnloadImage(im);
    } else check("transition_wipe_down_mid", 0);

    /* Grade checks against known scene colours. */
    V2dGradeParams gid = { 1.0f, 1.0f, 1.0f };
    im = v21_grade_frame(rt, src, dst, &gid, NULL);
    if (im.data) {
        Color c = GetImageColor(im, k_probe_x[P_CENTER], k_probe_y[P_CENTER]);
        Color r = GetImageColor(im, k_probe_x[P_REDBAR], k_probe_y[P_REDBAR]);
        Color g = GetImageColor(im, rx, 300);
        check("grade_identity", near_color(c, C_GRAY, 3) && near_color(r, C_RED, 3) &&
                                    near_color(g, C_BG, 3));
        UnloadImage(im);
    } else check("grade_identity", 0);

    V2dGradeParams gsat = { 1.0f, 1.0f, 0.0f };
    im = v21_grade_frame(rt, src, dst, &gsat, "fx_grade.png");
    if (im.data) {
        Color r = GetImageColor(im, k_probe_x[P_REDBAR], k_probe_y[P_REDBAR]);
        Color y = GetImageColor(im, 560, 60);
        Color g = GetImageColor(im, rx, 300);
        int dmax = abs((int)r.r - (int)r.g);
        if (abs((int)r.r - (int)r.b) > dmax) dmax = abs((int)r.r - (int)r.b);
        if (abs((int)r.g - (int)r.b) > dmax) dmax = abs((int)r.g - (int)r.b);
        TraceLog(LOG_INFO, "FX v21 grade sat0 red=%d,%d,%d yellow=%d,%d,%d bg=%d,%d,%d",
                 r.r, r.g, r.b, y.r, y.g, y.b, g.r, g.g, g.b);
        check("grade_sat0", dmax <= 4 && abs((int)r.r - 76) <= 5 &&
                                abs((int)y.r - 226) <= 6 && abs((int)g.r - 90) <= 6);
        UnloadImage(im);
    } else check("grade_sat0", 0);

    V2dGradeParams gbr = { 0.5f, 1.0f, 1.0f };
    im = v21_grade_frame(rt, src, dst, &gbr, NULL);
    if (im.data) {
        Color c = GetImageColor(im, k_probe_x[P_CENTER], k_probe_y[P_CENTER]);
        Color r = GetImageColor(im, k_probe_x[P_REDBAR], k_probe_y[P_REDBAR]);
        check("grade_brightness_half", near_color(c, (Color){ 64, 64, 64, 255 }, 4) &&
                                           abs((int)r.r - 128) <= 5 && r.g < 5 && r.b < 5);
        UnloadImage(im);
    } else check("grade_brightness_half", 0);

    V2dGradeParams gcon = { 1.0f, 1.5f, 1.0f };
    im = v21_grade_frame(rt, src, dst, &gcon, NULL);
    if (im.data) {
        Color g = GetImageColor(im, rx, 300);
        Color c = GetImageColor(im, k_probe_x[P_CENTER], k_probe_y[P_CENTER]);
        check("grade_contrast_15", abs((int)g.r - 32) <= 6 && abs((int)g.g - 80) <= 6 &&
                                       abs((int)g.b - 128) <= 6 && near_color(c, C_GRAY, 5));
        UnloadImage(im);
    } else check("grade_contrast_15", 0);
}

typedef struct FxCase {
    int effect; /* -1 = DrawTexturePro reference for NONE parity */
    float strength;
    float time;
    int screenshot;
    const char *shot_name;
} FxCase;

static const FxCase k_cases[] = {
    { -1, 1.0f, 0.0f, 0, NULL },
    { V2D_EFFECT_NONE, 1.0f, 0.0f, 1, "fx_none.png" },
    { V2D_EFFECT_SCANLINES, 0.0f, 0.0f, 0, NULL },
    { V2D_EFFECT_SCANLINES, 0.5f, 0.0f, 0, NULL },
    { V2D_EFFECT_SCANLINES, 1.0f, 0.0f, 1, "fx_scanlines.png" },
    { V2D_EFFECT_VIGNETTE, 0.0f, 0.0f, 0, NULL },
    { V2D_EFFECT_VIGNETTE, 0.5f, 0.0f, 0, NULL },
    { V2D_EFFECT_VIGNETTE, 1.0f, 0.0f, 1, "fx_vignette.png" },
    { V2D_EFFECT_CRT, 0.0f, 0.0f, 0, NULL },
    { V2D_EFFECT_CRT, 0.5f, 0.0f, 0, NULL },
    { V2D_EFFECT_CRT, 1.0f, 0.0f, 1, "fx_crt.png" },
    { V2D_EFFECT_CRT, 1.0f, 3.0f, 0, NULL },
    { V2D_EFFECT_DESATURATE, 0.0f, 0.0f, 0, NULL },
    { V2D_EFFECT_DESATURATE, 0.5f, 0.0f, 0, NULL },
    { V2D_EFFECT_DESATURATE, 1.0f, 0.0f, 1, "fx_desaturate.png" },
    { V2D_EFFECT_PIXELATE, 0.0f, 0.0f, 0, NULL },
    { V2D_EFFECT_PIXELATE, 0.5f, 0.0f, 0, NULL },
    { V2D_EFFECT_PIXELATE, 1.0f, 0.0f, 1, "fx_pixelate.png" },
};

int main(void)
{
    InitWindow(FX_W, FX_H, "v2d raylib_effects");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    RenderTexture2D rt = LoadRenderTexture(FX_W, FX_H);
    check("rt_valid", IsRenderTextureValid(rt) && rt.texture.id != 0u);
    if (!IsRenderTextureValid(rt)) {
        v2d_request_close();
        CloseWindow();
        return 1;
    }

    Rectangle src = { 0.0f, 0.0f, (float)rt.texture.width, (float)rt.texture.height };
    Rectangle dst = { 0.0f, 0.0f, (float)FX_W, (float)FX_H };

#if !FX_CHAIN_ONLY
    RenderTexture2D rt_to = LoadRenderTexture(FX_W, FX_H);
    check("rt_to_valid", IsRenderTextureValid(rt_to));
    if (!IsRenderTextureValid(rt_to)) {
        v2d_request_close();
        CloseWindow();
        return 1;
    }
#endif

    unsigned long long rec_min = ~0ull;
    unsigned long long rec_total = 0;
    int rec_samples = 0;

#if !FX_CHAIN_ONLY && !FX_V21_ONLY
    /* Warm-up frames: compile/load the effect shader and settle the display queue. */
    for (int i = 0; i < 4; i++) {
        BeginDrawing();
        draw_scene_rt(rt, 200);
        ClearBackground(BLACK);
        v2d_effect_draw(rt.texture, src, dst, V2D_EFFECT_NONE, NULL);
        EndDrawing();
    }

    uint32_t pro_hash = 0u;
    Color pro_probes[P_COUNT];
    memset(pro_probes, 0, sizeof(pro_probes));
    int have_pro = 0;
    int have_none = 0;
    int scan_odd05 = 0, scan_odd10 = 0;
    int vig_corner05 = 0, vig_corner10 = 0;
    int crt_split05 = 0, crt_split10 = 0;
    Color crt_t0_center = { 0 };
    int have_crt_t0 = 0;
    int desat_delta05 = 0, desat_r05 = 0, desat_r10 = 0;

    const int case_count = (int)(sizeof(k_cases) / sizeof(k_cases[0]));
    for (int ci = 0; ci < case_count; ci++) {
        const FxCase *c = &k_cases[ci];
        BeginDrawing();
        draw_scene_rt(rt, 200);
        ClearBackground(BLACK);
        if (c->effect < 0) {
            DrawTexturePro(rt.texture, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        } else {
            V2dEffectParams p = { c->strength, c->time };
            uint64_t t0 = (uint64_t)sceKernelGetProcessTimeWide();
            v2d_effect_draw(rt.texture, src, dst, (V2dEffect)c->effect, &p);
            uint64_t t1 = (uint64_t)sceKernelGetProcessTimeWide();
            unsigned long long dt = (unsigned long long)(t1 - t0);
            if (dt < rec_min) rec_min = dt;
            rec_total += dt;
            rec_samples++;
        }
        EndDrawing();

        Image shot = LoadImageFromScreen();
        if (!shot.data || shot.width != FX_W || shot.height != FX_H) {
            char nm[64];
            snprintf(nm, sizeof(nm), "readback_case_%d", ci);
            check(nm, 0);
            if (shot.data) UnloadImage(shot);
            continue;
        }

        Color cur[P_COUNT];
        for (int i = 0; i < P_COUNT; i++) cur[i] = probe_at(&shot, i);

        TraceLog(LOG_INFO,
                 "FX effect=%d strength=%.2f time=%.2f center=%d,%d,%d even=%d,%d,%d "
                 "odd=%d,%d,%d corner=%d,%d,%d red=%d,%d,%d split=%d,%d,%d "
                 "pA=%d,%d,%d pB=%d,%d,%d pPrev=%d,%d,%d pLine=%d,%d,%d",
                 c->effect, c->strength, c->time, cur[P_CENTER].r, cur[P_CENTER].g,
                 cur[P_CENTER].b, cur[P_EVEN].r, cur[P_EVEN].g, cur[P_EVEN].b, cur[P_ODD].r,
                 cur[P_ODD].g, cur[P_ODD].b, cur[P_CORNER].r, cur[P_CORNER].g, cur[P_CORNER].b,
                 cur[P_REDBAR].r, cur[P_REDBAR].g, cur[P_REDBAR].b, cur[P_SPLIT].r,
                 cur[P_SPLIT].g, cur[P_SPLIT].b, cur[P_PIX_A].r, cur[P_PIX_A].g, cur[P_PIX_A].b,
                 cur[P_PIX_B].r, cur[P_PIX_B].g, cur[P_PIX_B].b, cur[P_PIX_PREV].r,
                 cur[P_PIX_PREV].g, cur[P_PIX_PREV].b, cur[P_PIX_LINE].r, cur[P_PIX_LINE].g,
                 cur[P_PIX_LINE].b);

        if (c->effect < 0) {
            pro_hash = hash_image(&shot);
            for (int i = 0; i < P_COUNT; i++) pro_probes[i] = cur[i];
            have_pro = 1;
            check("probe_ref_red", cur[P_REDBAR].r > 240 && cur[P_REDBAR].g < 15 &&
                                       cur[P_REDBAR].b < 15);
            check("probe_ref_gray", near_color(cur[P_CENTER], C_GRAY, 4));
            check("probe_ref_bg", near_color(cur[P_PIX_A], C_BG, 8));
            check("probe_ref_corner", near_color(cur[P_CORNER], C_BG, 8));
            check("probe_ref_line", cur[P_PIX_LINE].r > 240 && cur[P_PIX_LINE].g > 240 &&
                                        cur[P_PIX_LINE].b > 240);
            check("probe_ref_split_green", cur[P_SPLIT].g > 240 && cur[P_SPLIT].r < 15);
        } else if (c->effect == V2D_EFFECT_NONE) {
            check("none_parity_hash", have_pro && hash_image(&shot) == pro_hash);
            int same = have_pro;
            for (int i = 0; i < P_COUNT && same; i++) {
                if (!near_color(cur[i], pro_probes[i], 0)) same = 0;
            }
            check("none_parity_pixels", same && near_color(cur[P_CENTER], C_GRAY, 2) &&
                                            cur[P_REDBAR].r > 240 && cur[P_SPLIT].g > 240 &&
                                            cur[P_PIX_LINE].r > 240);
            for (int i = 0; i < P_COUNT; i++) s_ref[i] = cur[i];
            have_none = 1;
        }

        if (have_none) {
            if (c->effect == V2D_EFFECT_SCANLINES) {
                if (c->strength == 0.0f) {
                    check("scan_s0_passthrough", near_all_ref(cur, 3));
                } else {
                    int expect_odd = (int)((float)s_ref[P_ODD].g *
                                           (1.0f - c->strength * 0.35f) + 0.5f);
                    check(c->strength == 0.5f ? "scan_s05_even" : "scan_s10_even",
                          near_color(cur[P_EVEN], s_ref[P_EVEN], 6));
                    check(c->strength == 0.5f ? "scan_s05_odd" : "scan_s10_odd",
                          abs((int)cur[P_ODD].g - expect_odd) <= 14 &&
                              cur[P_ODD].g < cur[P_EVEN].g - 12);
                    if (c->strength == 0.5f) scan_odd05 = cur[P_ODD].g;
                    if (c->strength == 1.0f) {
                        scan_odd10 = cur[P_ODD].g;
                        check("scan_odd_decreases", scan_odd10 < scan_odd05 - 10);
                    }
                }
            } else if (c->effect == V2D_EFFECT_VIGNETTE) {
                if (c->strength == 0.0f) {
                    check("vignette_s0_passthrough", near_all_ref(cur, 3));
                } else {
                    int expect_corner = (int)((float)s_ref[P_CORNER].r *
                                              (1.0f - c->strength * 0.80f) + 0.5f);
                    check(c->strength == 0.5f ? "vignette_s05_center" : "vignette_s10_center",
                          near_color(cur[P_CENTER], s_ref[P_CENTER], 6));
                    check(c->strength == 0.5f ? "vignette_s05_corner" : "vignette_s10_corner",
                          abs((int)cur[P_CORNER].r - expect_corner) <= 18 &&
                              cur[P_CORNER].r < s_ref[P_CORNER].r - 15);
                    if (c->strength == 0.5f) vig_corner05 = cur[P_CORNER].r;
                    if (c->strength == 1.0f) {
                        vig_corner10 = cur[P_CORNER].r;
                        check("vignette_corner_decreases", vig_corner10 < vig_corner05 - 15 &&
                                                               vig_corner10 < 25);
                    }
                }
            } else if (c->effect == V2D_EFFECT_CRT) {
                if (c->strength == 0.0f) {
                    check("crt_s0_passthrough", near_all_ref(cur, 4));
                } else if (c->time == 0.0f) {
                    check(c->strength == 0.5f ? "crt_s05_center" : "crt_s10_center",
                          near_color(cur[P_CENTER], s_ref[P_CENTER], 8));
                    check(c->strength == 0.5f ? "crt_s05_edge" : "crt_s10_edge",
                          cur[P_CORNER].r < 30 && cur[P_CORNER].g < 30 &&
                              cur[P_CORNER].b < 30);
                    int split_ok = c->strength == 0.5f ? (cur[P_SPLIT].r > 80)
                                                       : (cur[P_SPLIT].r > 170);
                    check(c->strength == 0.5f ? "crt_s05_split" : "crt_s10_split",
                          split_ok && cur[P_SPLIT].g > 150 && cur[P_SPLIT].b < 90);
                    if (c->strength == 0.5f) crt_split05 = cur[P_SPLIT].r;
                    if (c->strength == 1.0f) {
                        crt_split10 = cur[P_SPLIT].r;
                        crt_t0_center = cur[P_CENTER];
                        have_crt_t0 = 1;
                        check("crt_split_increases", crt_split10 > crt_split05 + 20);
                    }
                } else if (c->strength == 1.0f && c->time == 3.0f) {
                    check("crt_time_varies", have_crt_t0 &&
                                                 cur[P_CENTER].b > crt_t0_center.b + 3);
                }
            } else if (c->effect == V2D_EFFECT_DESATURATE) {
                if (c->strength == 0.0f) {
                    check("desat_s0_passthrough", near_all_ref(cur, 3));
                } else if (c->strength == 0.5f) {
                    int delta = (int)cur[P_REDBAR].r - (int)cur[P_REDBAR].g;
                    desat_delta05 = delta;
                    desat_r05 = cur[P_REDBAR].r;
                    check("desat_s05_redbar", delta >= 110 && delta <= 145);
                } else if (c->strength == 1.0f) {
                    Color cbar = cur[P_REDBAR];
                    int maxc = cbar.r > cbar.g ? cbar.r : cbar.g;
                    if (cbar.b > maxc) maxc = cbar.b;
                    int minc = cbar.r < cbar.g ? cbar.r : cbar.g;
                    if (cbar.b < minc) minc = cbar.b;
                    desat_r10 = cbar.r;
                    check("desat_s10_channels_equal", maxc - minc <= 4 && cbar.r >= 65 &&
                                                          cbar.r <= 88);
                    check("desat_decreases", desat_r05 > desat_r10 + 30);
                }
            } else if (c->effect == V2D_EFFECT_PIXELATE) {
                if (c->strength == 0.0f) {
                    check("pix_s0_passthrough", near_all_ref(cur, 3));
                } else if (c->strength == 0.5f) {
                    check("pix_s05_blocks8", near_color(cur[P_PIX_A], s_ref[P_PIX_A], 14) &&
                                                 near_color(cur[P_PIX_B], s_ref[P_PIX_B], 14) &&
                                                 near_color(cur[P_PIX_A], cur[P_PIX_B], 3) &&
                                                 cur[P_PIX_LINE].r < 150);
                } else if (c->strength == 1.0f) {
                    Color a = cur[P_PIX_A];
                    Color b = cur[P_PIX_B];
                    check("pix_s10_blocks16",
                          a.r > 220 && a.g > 220 && a.b > 220 && b.r > 220 && b.g > 220 &&
                              b.b > 220 && near_color(a, b, 3) &&
                              near_color(cur[P_PIX_PREV], s_ref[P_PIX_PREV], 14) &&
                              near_color(cur[P_PIX_LINE], a, 8));
                }
            }
        }

        if (c->screenshot && c->shot_name) TakeScreenshot(c->shot_name);
        UnloadImage(shot);
    }

#endif /* !FX_CHAIN_ONLY && !FX_V21_ONLY */

#if !FX_V21_ONLY
    /* Chained two-pass check: DESATURATE (pass 1) into a second RT, then CRT (pass 2). */
    RenderTexture2D rt2 = LoadRenderTexture(FX_W, FX_H);
    check("rt2_valid", IsRenderTextureValid(rt2));
    if (IsRenderTextureValid(rt2)) {
        BeginDrawing();
        draw_scene_rt(rt, 200);
        BeginTextureMode(rt2);
        ClearBackground(BLACK);
        V2dEffectParams pd = { 1.0f, 0.0f };
        v2d_effect_draw(rt.texture, src, dst, V2D_EFFECT_DESATURATE, &pd);
        EndTextureMode();
        ClearBackground(BLACK);
        V2dEffectParams pc = { 1.0f, 0.0f };
        v2d_effect_draw(rt2.texture, src, dst, V2D_EFFECT_CRT, &pc);
        EndDrawing();

        Image cshot = LoadImageFromScreen();
        if (!cshot.data || cshot.width != FX_W || cshot.height != FX_H) {
            check("chain_readback", 0);
        } else {
            Color red = GetImageColor(cshot, k_probe_x[P_REDBAR], k_probe_y[P_REDBAR]);
            Color corner = GetImageColor(cshot, k_probe_x[P_CORNER], k_probe_y[P_CORNER]);
            Color center = GetImageColor(cshot, k_probe_x[P_CENTER], k_probe_y[P_CENTER]);
            int maxc = red.r > red.g ? red.r : red.g;
            if (red.b > maxc) maxc = red.b;
            int minc = red.r < red.g ? red.r : red.g;
            if (red.b < minc) minc = red.b;
            TraceLog(LOG_INFO, "FX chain red=%d,%d,%d corner=%d,%d,%d center=%d,%d,%d",
                     red.r, red.g, red.b, corner.r, corner.g, corner.b,
                     center.r, center.g, center.b);
            check("chain_readback", 1);
            check("chain_desat_grayscale", maxc - minc <= 6 && red.r > 20 && red.r < 140);
            check("chain_crt_vignette", corner.r < 30 && corner.g < 30 && corner.b < 30);
            check("chain_center_kept", near_color(center, C_GRAY, 10));
            UnloadImage(cshot);
            TakeScreenshot("fx_chain.png");
        }
        UnloadRenderTexture(rt2);
    }
#endif /* !FX_V21_ONLY */

#if !FX_CHAIN_ONLY
    run_v21_checks(rt, rt_to, src, dst);
#endif

#if !FX_CHAIN_ONLY && !FX_V21_ONLY
    /* Animated CRT pass: moving marker + time-varying roll. */
    for (int i = 0; i < 30 && !WindowShouldClose(); i++) {
        int marker_x = 60 + (i * 29) % 840;
        BeginDrawing();
        draw_scene_rt(rt, marker_x);
        ClearBackground(BLACK);
        V2dEffectParams p = { 1.0f, (float)i * 0.1f };
        v2d_effect_draw(rt.texture, src, dst, V2D_EFFECT_CRT, &p);
        EndDrawing();
        if (i == 15) TakeScreenshot("fx_crt_anim.png");
    }
#endif /* !FX_CHAIN_ONLY && !FX_V21_ONLY */

#if !FX_CHAIN_ONLY && !FX_V21_ONLY
    check("effects_ran", rec_samples >= 17);
#endif
    unsigned long long rec_avg = rec_samples ? rec_total / (unsigned long long)rec_samples : 0ull;
    V2dStats st;
    memset(&st, 0, sizeof(st));
    v2d_stats(&st);
    V2dTextureStats ts;
    memset(&ts, 0, sizeof(ts));
    v2d_texture_get_stats(&ts);
    V2dMemoryStats ms;
    memset(&ms, 0, sizeof(ms));
    v2d_memory_stats(&ms);
    TraceLog(LOG_INFO,
             "FX record_cost fullscreen 960x544: min=%llu us avg=%llu us samples=%d (CPU record "
             "call only, grade D)",
             rec_min == ~0ull ? 0ull : rec_min, rec_avg, rec_samples);
    TraceLog(LOG_INFO,
             "FX SUMMARY pass=%d fail=%d draws=%u vertices=%u tex_live=%u tex_bytes=%u "
             "cdram=%u/%u main=%u/%u build=%s",
             g_pass, g_fail, st.draws, st.vertices, ts.live, ts.bytes, ms.cdram_used,
             ms.cdram_total, ms.main_used, ms.main_total, v2d_build_id());

#if !FX_CHAIN_ONLY
    UnloadRenderTexture(rt_to);
#endif
    UnloadRenderTexture(rt);
    v2d_request_close();
    CloseWindow();
    return g_fail ? 1 : 0;
}
