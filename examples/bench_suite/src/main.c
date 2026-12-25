/* S11 benchmark suite: clock/pacing probe + bunnymark/shapes/text/blit routes.
 * Build with BENCH_SET_CLOCKS=1 for the 444/222/222/166 configuration or 0 for
 * default clocks. Logs one machine-readable BENCH line per measurement window. */
#include <raylib.h>
#include <v2d.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>

#ifndef BENCH_SET_CLOCKS
#define BENCH_SET_CLOCKS 1
#endif

#define MAX_BUNNIES 20000
#define WARMUP_FRAMES 60
#define MEASURE_FRAMES 300

typedef struct Bunny {
    float x, y, vx, vy, rot;
    Color color;
} Bunny;

static Bunny s_bunnies[MAX_BUNNIES];
static V2dSprite s_sprites[MAX_BUNNIES];
static Texture2D s_bunny_tex;
static Texture2D s_blit_tex;
static Texture2D s_blit_alpha_tex;
static int s_bunny_count;
static int s_bunny_rot = 1;
static char s_text_lines[20][128];

static int s_route; /* 0 bunnymark, 1 shapes, 2 text, 3 blit, 4 blit_alpha */

static uint64_t now_us(void)
{
    return (uint64_t)sceKernelGetProcessTimeWide();
}

static void clocks_str(char *buf, size_t n)
{
    snprintf(buf, n, "%d/%d/%d/%d", scePowerGetArmClockFrequency(),
             scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(),
             scePowerGetGpuXbarClockFrequency());
}

static void probe_clocks(void)
{
    char before[32], after[32];
    clocks_str(before, sizeof(before));
    int r1 = 0, r2 = 0, r3 = 0, r4 = 0;
#if BENCH_SET_CLOCKS
    r1 = scePowerSetArmClockFrequency(444);
    r2 = scePowerSetBusClockFrequency(222);
    r3 = scePowerSetGpuClockFrequency(222);
    r4 = scePowerSetGpuXbarClockFrequency(166);
#endif
    clocks_str(after, sizeof(after));
    TraceLog(LOG_INFO,
             "BENCH probe: clocks_before=%s clocks_after=%s set_ret=0x%08X,0x%08X,0x%08X,0x%08X set_clocks=%d",
             before, after, (unsigned)r1, (unsigned)r2, (unsigned)r3, (unsigned)r4,
             BENCH_SET_CLOCKS);
}

static void probe_pacing(void)
{
    for (int interval = 1; interval >= 0; interval--) {
        v2d_set_vblank_interval(interval);
        uint64_t prev = 0, cpu_sum = 0, wall_sum = 0;
        int n = 120;
        for (int i = 0; i < n + 10; i++) {
            uint64_t t0 = now_us();
            BeginDrawing();
            uint64_t d0 = now_us();
            ClearBackground((Color){ 18, 20, 30, 255 });
            DrawRectangle(100, 100, 200, 100, BLUE);
            uint64_t d1 = now_us();
            EndDrawing();
            uint64_t t1 = now_us();
            if (i >= 10) {
                cpu_sum += (t1 - t0);
                if (prev) wall_sum += (t0 - prev);
                prev = t0;
            }
            (void)d0;
            (void)d1;
        }
        double denom = (double)(n - 1);
        TraceLog(LOG_INFO,
                 "BENCH pacing: interval=%d frames=%d cpu_avg_ms=%.3f wall_avg_ms=%.3f fps=%.1f",
                 interval, n, (double)cpu_sum / (double)n / 1000.0,
                 (double)wall_sum / denom / 1000.0,
                 wall_sum ? 1000000.0 * denom / (double)wall_sum : 0.0);
    }
    v2d_set_vblank_interval(1);
}

static void bunnymark_spawn(int count)
{
    SetRandomSeed(12345);
    for (int i = 0; i < count; i++) {
        Bunny *b = &s_bunnies[i];
        b->x = (float)GetRandomValue(30, 930);
        b->y = (float)GetRandomValue(30, 514);
        b->vx = (float)GetRandomValue(-250, 250);
        b->vy = (float)GetRandomValue(-250, 250);
        b->rot = (float)GetRandomValue(0, 359);
        b->color = (Color){ (unsigned char)GetRandomValue(50, 240),
                            (unsigned char)GetRandomValue(80, 240),
                            (unsigned char)GetRandomValue(100, 240), 255 };
    }
}

static void route_update(double dt)
{
    if (s_route == 0) {
        for (int i = 0; i < s_bunny_count; i++) {
            Bunny *b = &s_bunnies[i];
            b->x += b->vx * (float)dt;
            b->y += b->vy * (float)dt;
            if (s_bunny_rot) b->rot += 60.0f * (float)dt;
            if (b->x < 16.0f || b->x > 944.0f) b->vx = -b->vx;
            if (b->y < 16.0f || b->y > 528.0f) b->vy = -b->vy;
            if (b->x < 16.0f) b->x = 16.0f;
            if (b->x > 944.0f) b->x = 944.0f;
            if (b->y < 16.0f) b->y = 16.0f;
            if (b->y > 528.0f) b->y = 528.0f;
            V2dSprite *s = &s_sprites[i];
            s->source = (Rectangle){ 0.0f, 0.0f, 32.0f, 32.0f };
            s->position = (Vector2){ b->x, b->y };
            s->rotation = s_bunny_rot ? b->rot : 0.0f;
            s->scale = 0.75f;
            s->tint = b->color;
        }
    }
}

static void route_draw(double t)
{
    if (s_route == 0) {
        v2d_draw_sprites(s_bunny_tex, s_sprites, s_bunny_count);
    } else if (s_route == 1) {
        for (int i = 0; i < 500; i++) {
            int x = 40 + (i * 37) % 880;
            int y = 40 + (i * 53) % 460;
            DrawCircleV((Vector2){ (float)x, (float)y }, 6.0f + (float)(i % 7), RED);
        }
        for (int i = 0; i < 200; i++) {
            float x0 = 20.0f + (float)(i * 17 % 900);
            float y0 = 20.0f + (float)(i * 29 % 500);
            DrawLineEx((Vector2){ x0, y0 }, (Vector2){ x0 + 60.0f, y0 + 15.0f },
                       1.0f + (float)(i % 4), GREEN);
        }
        for (int i = 0; i < 100; i++) {
            Rectangle r = { 30.0f + (float)(i * 23 % 800), 30.0f + (float)(i * 31 % 450),
                            50.0f, 32.0f };
            DrawRectangleRounded(r, 0.4f, 6, BLUE);
        }
        for (int i = 0; i < 100; i++) {
            float x = 40.0f + (float)(i * 41 % 820);
            float y = 40.0f + (float)(i * 19 % 430);
            DrawTriangle((Vector2){ x, y }, (Vector2){ x + 24.0f, y },
                         (Vector2){ x + 12.0f, y + 24.0f }, YELLOW);
        }
    } else if (s_route == 2) {
        for (int i = 0; i < 20; i++) {
            DrawTextEx(GetFontDefault(), s_text_lines[i], (Vector2){ 20.0f, 8.0f + i * 26.0f },
                       20.0f, 2.0f, RAYWHITE);
        }
        DrawTextEx(GetFontDefault(), TextFormat("moving t=%.1f 1234567890 abcdefghijklmnopqrstuvwxyz", t),
                   (Vector2){ 20.0f + (float)((int)(t * 60.0) % 200), 520.0f }, 20.0f, 2.0f,
                   LIME);
    } else if (s_route == 3) {
        DrawTexturePro(s_blit_tex, (Rectangle){ 0, 0, 1024, 1024 },
                       (Rectangle){ 0, 0, 960, 544 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
    } else if (s_route == 4) {
        DrawTexturePro(s_blit_alpha_tex, (Rectangle){ 0, 0, 1024, 1024 },
                       (Rectangle){ 0, 0, 960, 544 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
    }
}

static void log_hist(const char *route, int count, int rot, int frames, int capped,
                     uint64_t cpu_sum, uint64_t cpu_min, uint64_t cpu_max, uint64_t draw_sum,
                     uint64_t wall_sum, int wall_n, const V2dStats *s0, const V2dStats *s1,
                     const V2dMemoryStats *m)
{
    char clocks[32];
    clocks_str(clocks, sizeof(clocks));
    double cpu_avg = (double)cpu_sum / (double)frames;
    double draw_avg = (double)draw_sum / (double)frames;
    double wall_avg = wall_n > 0 ? (double)wall_sum / (double)wall_n : 0.0;
    TraceLog(LOG_INFO,
             "BENCH route=%s count=%d rot=%d capped=%d clocks=%s frames=%d cpu_avg_us=%.0f cpu_min_us=%llu cpu_max_us=%llu draw_avg_us=%.0f wall_avg_ms=%.3f fps=%.1f draws=%u vertices=%u tex_sw=%u prog_sw=%u tex_live=%u tex_bytes=%u pool_cdram=%u/%u pool_main=%u/%u build=%s",
             route, count, rot, capped, clocks, frames, cpu_avg, (unsigned long long)cpu_min,
             (unsigned long long)cpu_max, draw_avg, wall_avg / 1000.0,
             wall_avg > 0.0 ? 1000000.0 / wall_avg : 0.0, s1->draws - s0->draws,
             s1->vertices - s0->vertices, s1->texture_switches - s0->texture_switches,
             s1->program_switches - s0->program_switches, s1->textures_live, s1->texture_bytes,
             m->cdram_used, m->cdram_total, m->main_used, m->main_total, v2d_build_id());
}

static void run_window(const char *route, int count, int rot, int frames, int capped)
{
    s_bunny_rot = rot;
    v2d_set_vblank_interval(capped ? 1 : 0);
    if (s_route == 0) {
        s_bunny_count = count;
        bunnymark_spawn(count);
    }
    for (int i = 0; i < WARMUP_FRAMES; i++) {
        route_update(1.0 / 60.0);
        BeginDrawing();
        ClearBackground((Color){ 18, 20, 30, 255 });
        route_draw(0.0);
        EndDrawing();
    }
    V2dStats s0, s1;
    V2dMemoryStats mem;
    memset(&s0, 0, sizeof(s0));
    memset(&s1, 0, sizeof(s1));
    memset(&mem, 0, sizeof(mem));
    v2d_stats(&s0);
    uint64_t cpu_sum = 0, cpu_min = ~0ULL, cpu_max = 0, draw_sum = 0, wall_sum = 0;
    uint64_t prev_b0 = 0;
    int wall_n = 0;
    for (int i = 0; i < frames; i++) {
        route_update(1.0 / 60.0);
        uint64_t b0 = now_us();
        BeginDrawing();
        uint64_t d0 = now_us();
        ClearBackground((Color){ 18, 20, 30, 255 });
        route_draw((double)i / 60.0);
        uint64_t d1 = now_us();
        EndDrawing();
        uint64_t b1 = now_us();
        uint64_t cpu = b1 - b0;
        cpu_sum += cpu;
        if (cpu < cpu_min) cpu_min = cpu;
        if (cpu > cpu_max) cpu_max = cpu;
        draw_sum += (d1 - d0);
        if (prev_b0) {
            wall_sum += (b0 - prev_b0);
            wall_n++;
        }
        prev_b0 = b0;
    }
    v2d_stats(&s1);
    v2d_memory_stats(&mem);
    log_hist(route, count, rot, frames, capped, cpu_sum, cpu_min, cpu_max, draw_sum, wall_sum,
             wall_n, &s0, &s1, &mem);
}

static void init_text_lines(void)
{
    for (int i = 0; i < 20; i++) {
        snprintf(s_text_lines[i], sizeof(s_text_lines[i]),
                 "line %02d: The quick brown fox jumps over the lazy dog 0123456789 v2d benchmark",
                 i);
    }
}

static void init_textures(void)
{
    Image bunny = GenImageColor(32, 32, (Color){ 0, 0, 0, 0 });
    ImageDrawCircleV(&bunny, (Vector2){ 16, 16 }, 12.0f, RAYWHITE);
    ImageDrawCircleV(&bunny, (Vector2){ 12, 12 }, 3.0f, RED);
    s_bunny_tex = LoadTextureFromImage(bunny);
    UnloadImage(bunny);

    Image img = GenImageGradientLinear(1024, 1024, 45, BLUE, RED);
    s_blit_tex = LoadTextureFromImage(img);
    Color *pixels = LoadImageColors(img);
    if (pixels) {
        for (int i = 0; i < 1024 * 1024; i++) pixels[i].a = 128;
        Image alpha;
        memset(&alpha, 0, sizeof(alpha));
        alpha.data = pixels;
        alpha.width = 1024;
        alpha.height = 1024;
        alpha.mipmaps = 1;
        alpha.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
        s_blit_alpha_tex = LoadTextureFromImage(alpha);
        UnloadImageColors(pixels);
    }
    UnloadImage(img);
}

int main(void)
{
    InitWindow(960, 544, "v2d bench suite");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    probe_clocks();
    probe_pacing();

    init_text_lines();
    init_textures();
    SetRandomSeed(12345);

    /* All windows run under SetTargetFPS(60)/vblank pacing so wall fps is the
     * shipped frame rate; draw_avg_us is the CPU record time (independent of pacing)
     * and shows headroom when the route is faster than 60 fps. */
    s_route = 0;
    run_window("bunnymark", 1000, 1, MEASURE_FRAMES, 1);
    run_window("bunnymark", 5000, 1, MEASURE_FRAMES, 1);
    run_window("bunnymark", 10000, 1, MEASURE_FRAMES, 1);
    run_window("bunnymark", 20000, 1, MEASURE_FRAMES, 1);
    run_window("bunnymark_rot0", 5000, 0, MEASURE_FRAMES, 1);

    s_route = 1;
    run_window("shapes", 900, 0, MEASURE_FRAMES, 1);

    s_route = 2;
    run_window("text", 20, 0, MEASURE_FRAMES, 1);

    s_route = 3;
    run_window("blit_opaque", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 4;
    run_window("blit_alpha", 960 * 544, 0, MEASURE_FRAMES, 1);

    V2dStats st;
    V2dMemoryStats mem;
    v2d_stats(&st);
    v2d_memory_stats(&mem);
    TraceLog(LOG_INFO,
             "BENCH final draws=%u vertices=%u tex_live=%u tex_bytes=%u cdram=%u/%u main=%u/%u fonts=%u pages=%u build=%s",
             st.draws, st.vertices, st.textures_live, st.texture_bytes, mem.cdram_used,
             mem.cdram_total, mem.main_used, mem.main_total, st.text_fonts, st.text_pages,
             v2d_build_id());
    UnloadTexture(s_bunny_tex);
    UnloadTexture(s_blit_tex);
    if (s_blit_alpha_tex.id) UnloadTexture(s_blit_alpha_tex);
    CloseWindow();
    return 0;
}
