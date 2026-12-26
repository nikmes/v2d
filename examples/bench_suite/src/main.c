/* S11 benchmark suite: clock/pacing probe + bunnymark/shapes/text/blit routes.
 * Build with BENCH_SET_CLOCKS=1 for the 444/222/222/166 configuration or 0 for
 * default clocks. Logs one machine-readable BENCH line per measurement window. */
#include <raylib.h>
#include <v2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#if defined(V2D_VITAGPROF) && V2D_VITAGPROF
#include <vitagprof.h>
#endif

#ifndef BENCH_SET_CLOCKS
#define BENCH_SET_CLOCKS 1
#endif

#define MAX_BUNNIES 20000
#ifndef BENCH_WARMUP_FRAMES
#define BENCH_WARMUP_FRAMES 60
#endif
#define WARMUP_FRAMES BENCH_WARMUP_FRAMES
#define MEASURE_FRAMES 300

#ifndef BENCH_HUD
#define BENCH_HUD 0
#endif
#ifndef BENCH_EFFECT_ONLY
#define BENCH_EFFECT_ONLY 0
#endif
#if defined(V2D_PROFILING) && V2D_PROFILING
#define BENCH_PROFILING_FLAG 1
#else
#define BENCH_PROFILING_FLAG 0
#endif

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

/* 0 bunnymark, 1 shapes, 2 text, 3 blit, 4 blit_alpha, 5 audio, 6 input,
 * 7 shapes_circle, 8 shapes_line, 9 shapes_rrect, 10 shapes_tri,
 * 11 effect_none, 12 effect_scanlines, 13 effect_vignette, 14 effect_crt,
 * 15 effect_desaturate, 16 effect_pixelate, 17 effect_chain (desat -> CRT),
 * 18 effect_crt_lowres (480x272 CRT target + 2x blit), 19 grade,
 * 20 transition_fade, 21 transition_dissolve, 22 transition_wipe,
 * 23 custom_shader (user Cg single-tap shader with a uniform). */
static int s_route;
static Shader s_custom_shader;
static int s_custom_loc = -1;
static int s_custom_ready;
static RenderTexture2D s_effect_rt;
static RenderTexture2D s_effect_rt2;
static RenderTexture2D s_effect_rt_to;
static RenderTexture2D s_effect_rt_lo;
static RenderTexture2D s_effect_rt_lo2;
static int s_effect_ready;
static int s_hud_enabled = BENCH_HUD;

/* ---- audio_mix route state ---- */
static int s_audio_ready;
static int s_audio_tick;
static int s_audio_next_sound;
static unsigned int s_audio_cb_phase;
static AudioStream s_audio_stream;
static Sound s_audio_sounds[4];
static int16_t s_sound_pcm[12000];

static void bench_audio_cb(void *buffer, unsigned int frames)
{
    int16_t *out = (int16_t *)buffer;
    for (unsigned int i = 0; i < frames; i++) {
        float v = sinf(6.2831853f * 220.0f * (float)s_audio_cb_phase / 48000.0f) * 0.12f;
        s_audio_cb_phase++;
        int16_t smp = (int16_t)(v * 32767.0f);
        out[i * 2] = smp;
        out[i * 2 + 1] = smp;
    }
}

static void bench_proc_stream(void *buffer, unsigned int frames)
{
    float *out = (float *)buffer;
    for (unsigned int i = 0; i < frames * 2u; i++) out[i] *= 0.5f;
}

static void bench_proc_mixed(void *buffer, unsigned int frames)
{
    float *out = (float *)buffer;
    for (unsigned int i = 0; i < frames * 2u; i++) out[i] *= 0.8f;
}

static void init_audio_bench(void)
{
    s_audio_ready = 0;
    s_audio_tick = 0;
    s_audio_next_sound = 0;
    s_audio_cb_phase = 0;
    memset(&s_audio_stream, 0, sizeof(s_audio_stream));
    memset(s_audio_sounds, 0, sizeof(s_audio_sounds));
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return;
    for (int i = 0; i < (int)(sizeof(s_sound_pcm) / sizeof(s_sound_pcm[0])); i++) {
        float v = sinf(6.2831853f * 330.0f * (float)i / 48000.0f) * 0.10f;
        s_sound_pcm[i] = (int16_t)(v * 32767.0f);
    }
    Wave w;
    memset(&w, 0, sizeof(w));
    w.frameCount = (unsigned int)(sizeof(s_sound_pcm) / sizeof(s_sound_pcm[0]));
    w.sampleRate = 48000;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = s_sound_pcm;
    int loaded = 0;
    for (int i = 0; i < 4; i++) {
        s_audio_sounds[i] = LoadSoundFromWave(w);
        if (IsSoundValid(s_audio_sounds[i])) loaded++;
    }
    s_audio_stream = LoadAudioStream(48000, 16, 2);
    if (IsAudioStreamValid(s_audio_stream)) {
        SetAudioStreamCallback(s_audio_stream, bench_audio_cb);
        AttachAudioStreamProcessor(s_audio_stream, bench_proc_stream);
        AttachAudioMixedProcessor(bench_proc_mixed);
        PlayAudioStream(s_audio_stream);
    }
    s_audio_ready = (loaded == 4 && IsAudioStreamValid(s_audio_stream)) ? 1 : 0;
}

static void cleanup_audio_bench(void)
{
    for (int i = 0; i < 4; i++) {
        if (IsSoundValid(s_audio_sounds[i])) UnloadSound(s_audio_sounds[i]);
    }
    if (IsAudioStreamValid(s_audio_stream)) {
        StopAudioStream(s_audio_stream);
        DetachAudioStreamProcessor(s_audio_stream, bench_proc_stream);
        DetachAudioMixedProcessor(bench_proc_mixed);
        SetAudioStreamCallback(s_audio_stream, NULL);
        UnloadAudioStream(s_audio_stream);
    }
    if (IsAudioDeviceReady()) CloseAudioDevice();
    s_audio_ready = 0;
}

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
    if (s_route == 5) {
        if (s_audio_ready && (s_audio_tick % 8) == 0) {
            Sound snd = s_audio_sounds[s_audio_next_sound];
            s_audio_next_sound = (s_audio_next_sound + 1) % 4;
            if (IsSoundValid(snd)) PlaySound(snd);
        }
        s_audio_tick++;
        return;
    }
    if (s_route == 6) return;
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

static void draw_shapes_circles(void)
{
    for (int i = 0; i < 500; i++) {
        int x = 40 + (i * 37) % 880;
        int y = 40 + (i * 53) % 460;
        DrawCircleV((Vector2){ (float)x, (float)y }, 6.0f + (float)(i % 7), RED);
    }
}

static void draw_shapes_lines(void)
{
    for (int i = 0; i < 200; i++) {
        float x0 = 20.0f + (float)(i * 17 % 900);
        float y0 = 20.0f + (float)(i * 29 % 500);
        DrawLineEx((Vector2){ x0, y0 }, (Vector2){ x0 + 60.0f, y0 + 15.0f },
                   1.0f + (float)(i % 4), GREEN);
    }
}

static void draw_shapes_rrects(void)
{
    for (int i = 0; i < 100; i++) {
        Rectangle r = { 30.0f + (float)(i * 23 % 800), 30.0f + (float)(i * 31 % 450),
                        50.0f, 32.0f };
        DrawRectangleRounded(r, 0.4f, 6, BLUE);
    }
}

static void draw_shapes_tris(void)
{
    for (int i = 0; i < 100; i++) {
        float x = 40.0f + (float)(i * 41 % 820);
        float y = 40.0f + (float)(i * 19 % 430);
        DrawTriangle((Vector2){ x, y }, (Vector2){ x + 24.0f, y },
                     (Vector2){ x + 12.0f, y + 24.0f }, YELLOW);
    }
}

static void route_draw(double t)
{
    if (s_route == 0) {
        v2d_draw_sprites(s_bunny_tex, s_sprites, s_bunny_count);
    } else if (s_route == 1) {
        draw_shapes_circles();
        draw_shapes_lines();
        draw_shapes_rrects();
        draw_shapes_tris();
    } else if (s_route == 7) {
        draw_shapes_circles();
    } else if (s_route == 8) {
        draw_shapes_lines();
    } else if (s_route == 9) {
        draw_shapes_rrects();
    } else if (s_route == 10) {
        draw_shapes_tris();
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
    } else if (s_route == 5) {
        DrawRectangle(20, 20, 120, 24, DARKGREEN);
    } else if (s_route == 6) {
        static volatile int sink;
        int acc = 0;
        for (int i = 0; i < 1000; i++) {
            Vector2 p = GetMousePosition();
            acc += (int)p.x + (int)p.y;
            acc += IsMouseButtonDown(MOUSE_BUTTON_LEFT) ? 1 : 0;
            acc += GetGestureDetected();
            acc += IsKeyDown(KEY_SPACE) ? 1 : 0;
            acc += (int)GetKeyName(KEY_SPACE)[0];
        }
        sink = acc;
    } else if (s_route >= 11 && s_route <= 16) {
        static const V2dEffect k_effects[6] = {
            V2D_EFFECT_NONE, V2D_EFFECT_SCANLINES, V2D_EFFECT_VIGNETTE,
            V2D_EFFECT_CRT, V2D_EFFECT_DESATURATE, V2D_EFFECT_PIXELATE,
        };
        if (s_effect_ready) {
            V2dEffect kind = k_effects[s_route - 11];
            V2dEffectParams p = { 1.0f, kind == V2D_EFFECT_CRT ? (float)t : 0.0f };
            v2d_effect_draw(s_effect_rt.texture,
                            (Rectangle){ 0, 0, 960, 544 },
                            (Rectangle){ 0, 0, 960, 544 }, kind, &p);
        }
    } else if (s_route == 17) {
        if (s_effect_ready) {
            V2dEffectParams pd = { 1.0f, 0.0f };
            BeginTextureMode(s_effect_rt2);
            ClearBackground((Color){ 0, 0, 0, 255 });
            v2d_effect_draw(s_effect_rt.texture,
                            (Rectangle){ 0, 0, 960, 544 },
                            (Rectangle){ 0, 0, 960, 544 },
                            V2D_EFFECT_DESATURATE, &pd);
            EndTextureMode();
            V2dEffectParams pc = { 0.8f, (float)t };
            v2d_effect_draw(s_effect_rt2.texture,
                            (Rectangle){ 0, 0, 960, 544 },
                            (Rectangle){ 0, 0, 960, 544 }, V2D_EFFECT_CRT, &pc);
        }
    } else if (s_route == 18) {
        if (s_effect_ready) {
            V2dEffectParams p = { 1.0f, (float)t };
            BeginTextureMode(s_effect_rt_lo2);
            ClearBackground((Color){ 0, 0, 0, 255 });
            v2d_effect_draw(s_effect_rt_lo.texture,
                            (Rectangle){ 0, 0, 480, 272 },
                            (Rectangle){ 0, 0, 480, 272 }, V2D_EFFECT_CRT, &p);
            EndTextureMode();
            DrawTexturePro(s_effect_rt_lo2.texture,
                           (Rectangle){ 0, 0, 480, 272 },
                           (Rectangle){ 0, 0, 960, 544 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
        }
    } else if (s_route == 19) {
        if (s_effect_ready) {
            V2dGradeParams gp = { 1.1f, 1.05f, 0.8f };
            v2d_grade_draw(s_effect_rt.texture,
                           (Rectangle){ 0, 0, 960, 544 },
                           (Rectangle){ 0, 0, 960, 544 }, &gp);
        }
    } else if (s_route >= 20 && s_route <= 22) {
        if (s_effect_ready) {
            static const V2dTransition k_trans[3] = {
                V2D_TRANSITION_FADE, V2D_TRANSITION_DISSOLVE, V2D_TRANSITION_WIPE_LEFT,
            };
            V2dTransitionParams tp = { 0.5f + 0.4f * sinf((float)t), 0.0f };
            v2d_transition_draw(s_effect_rt.texture, s_effect_rt_to.texture,
                                (Rectangle){ 0, 0, 960, 544 },
                                (Rectangle){ 0, 0, 960, 544 },
                                k_trans[s_route - 20], &tp);
        }
    } else if (s_route == 23) {
        if (s_effect_ready && s_custom_ready) {
            BeginShaderMode(s_custom_shader);
            DrawTexturePro(s_effect_rt.texture, (Rectangle){ 0, 0, 960, 544 },
                           (Rectangle){ 0, 0, 960, 544 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            EndShaderMode();
        }
    }
    (void)t;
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
    V2dAudioStats a;
    v2d_audio_stats(&a);
    TraceLog(LOG_INFO,
             "BENCH route=%s count=%d rot=%d capped=%d clocks=%s frames=%d cpu_avg_us=%.0f cpu_min_us=%llu cpu_max_us=%llu draw_avg_us=%.0f wall_avg_ms=%.3f fps=%.1f draws=%u vertices=%u tex_sw=%u prog_sw=%u tex_live=%u tex_bytes=%u pool_cdram=%u/%u pool_main=%u/%u hud=%d profiling=%d mix_avg_us=%u mix_max_us=%u xruns=%u stream_underruns=%u clipped=%u build=%s",
             route, count, rot, capped, clocks, frames, cpu_avg, (unsigned long long)cpu_min,
             (unsigned long long)cpu_max, draw_avg, wall_avg / 1000.0,
             wall_avg > 0.0 ? 1000000.0 / wall_avg : 0.0, s1->draws - s0->draws,
             s1->vertices - s0->vertices, s1->texture_switches - s0->texture_switches,
             s1->program_switches - s0->program_switches, s1->textures_live, s1->texture_bytes,
             m->cdram_used, m->cdram_total, m->main_used, m->main_total, s_hud_enabled,
             BENCH_PROFILING_FLAG, a.mix_us_avg, a.mix_us_max, a.xruns, a.stream_underruns,
             a.clipped, v2d_build_id());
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
        if (s_hud_enabled) v2d_prof_draw_hud(96, 8);
        EndDrawing();
#if BENCH_HUD
        static int s_hud_shot_done;
        if (!s_hud_shot_done && s_route == 0 && i == 10) {
            s_hud_shot_done = 1;
            TakeScreenshot("bench_hud.png");
        }
#endif
    }
    v2d_prof_reset();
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
        if (s_hud_enabled) v2d_prof_draw_hud(96, 8);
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
    v2d_prof_log();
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


static void init_effect_bench(void)
{
    memset(&s_effect_rt, 0, sizeof(s_effect_rt));
    memset(&s_effect_rt2, 0, sizeof(s_effect_rt2));
    memset(&s_effect_rt_to, 0, sizeof(s_effect_rt_to));
    memset(&s_effect_rt_lo, 0, sizeof(s_effect_rt_lo));
    memset(&s_effect_rt_lo2, 0, sizeof(s_effect_rt_lo2));
    s_effect_ready = 0;
    s_custom_ready = 0;
    s_custom_loc = -1;
    static const char *FS_BENCH =
        "half4 main(half4 vColor : COLOR0, float2 vUV : TEXCOORD0,\n"
        "           uniform sampler2D texture0 : TEXUNIT0,\n"
        "           uniform float4 uTint) : COLOR\n"
        "{\n"
        "    half4 c = (half4)tex2D(texture0, vUV);\n"
        "    return c * vColor * (half4)uTint;\n"
        "}\n";
    s_custom_shader = LoadShaderFromMemory(NULL, FS_BENCH);
    s_custom_ready = IsShaderValid(s_custom_shader);
    if (s_custom_ready) {
        s_custom_loc = GetShaderLocation(s_custom_shader, "uTint");
        float tint[4] = { 1.0f, 0.9f, 0.8f, 1.0f };
        SetShaderValue(s_custom_shader, s_custom_loc, tint, SHADER_UNIFORM_VEC4);
    }
    TraceLog(LOG_INFO, "effect bench: custom_shader %s", s_custom_ready ? "ready" : "unavailable");
    s_effect_rt = LoadRenderTexture(960, 544);
    s_effect_rt2 = LoadRenderTexture(960, 544);
    s_effect_rt_to = LoadRenderTexture(960, 544);
    s_effect_rt_lo = LoadRenderTexture(480, 272);
    s_effect_rt_lo2 = LoadRenderTexture(480, 272);
    if (!IsRenderTextureValid(s_effect_rt) || !IsRenderTextureValid(s_effect_rt2) ||
        !IsRenderTextureValid(s_effect_rt_to) || !IsRenderTextureValid(s_effect_rt_lo) ||
        !IsRenderTextureValid(s_effect_rt_lo2)) {
        TraceLog(LOG_WARNING, "effect bench: render target init failed");
        return;
    }
    SetTextureFilter(s_effect_rt_lo2.texture, TEXTURE_FILTER_POINT);
    static const Color bars[6] = {
        { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 },
        { 255, 255, 0, 255 }, { 0, 255, 255, 255 }, { 255, 0, 255, 255 },
    };
    BeginDrawing();
    BeginTextureMode(s_effect_rt);
    ClearBackground((Color){ 18, 20, 30, 255 });
    DrawRectangleGradientH(0, 300, 960, 244, (Color){ 40, 60, 120, 255 },
                           (Color){ 160, 60, 40, 255 });
    for (int i = 0; i < 6; i++) DrawRectangle(i * 160, 0, 160, 140, bars[i]);
    for (int x = 0; x < 960; x += 64) DrawRectangle(x, 0, 2, 544, (Color){ 200, 200, 200, 255 });
    for (int y = 0; y < 544; y += 64) DrawRectangle(0, y, 960, 2, (Color){ 200, 200, 200, 255 });
    DrawRectangle(440, 220, 80, 64, (Color){ 128, 128, 128, 255 });
    DrawText("V2D EFFECT BENCH", 40, 180, 36, WHITE);
    EndTextureMode();
    BeginTextureMode(s_effect_rt_to);
    ClearBackground((Color){ 200, 80, 40, 255 });
    EndTextureMode();
    BeginTextureMode(s_effect_rt_lo);
    ClearBackground((Color){ 18, 20, 30, 255 });
    DrawRectangleGradientH(0, 150, 480, 122, (Color){ 40, 60, 120, 255 },
                           (Color){ 160, 60, 40, 255 });
    for (int i = 0; i < 6; i++) DrawRectangle(i * 80, 0, 80, 70, bars[i]);
    for (int x = 0; x < 480; x += 32) DrawRectangle(x, 0, 1, 272, (Color){ 200, 200, 200, 255 });
    for (int y = 0; y < 272; y += 32) DrawRectangle(0, y, 480, 1, (Color){ 200, 200, 200, 255 });
    DrawRectangle(220, 110, 40, 32, (Color){ 128, 128, 128, 255 });
    DrawText("FX BENCH", 20, 90, 24, WHITE);
    EndTextureMode();
    EndDrawing();
    s_effect_ready = 1;
}

static uint64_t load_now_us(void)
{
    return (uint64_t)sceKernelGetProcessTimeWide();
}

static void log_load(const char *op, int bytes, int iter, uint64_t sum, uint64_t mn, uint64_t mx)
{
    uint64_t avg = iter > 0 ? sum / (uint64_t)iter : 0;
    TraceLog(LOG_INFO, "BENCH load op=%s bytes=%d iter=%d avg_us=%llu min_us=%llu max_us=%llu",
             op, bytes, iter, (unsigned long long)avg, (unsigned long long)mn,
             (unsigned long long)mx);
}

static void run_load_bench(void)
{
    static unsigned char buf[65536];
    static char b64[90000];
    static unsigned char comp_copy[70000];
    static volatile unsigned int sink;
    int ok = 1;
    for (int i = 0; i < (int)sizeof(buf); i++) buf[i] = (unsigned char)((i * 37 + i / 7) & 0xFF);
    const int iters = 10;
    uint64_t sum, mn, mx;

    /* Hashes */
    uint64_t t0 = load_now_us();
    sink = ComputeCRC32(buf, (int)sizeof(buf));
    (void)(load_now_us() - t0);
    sum = 0; mn = ~0ULL; mx = 0;
    for (int i = 0; i < iters; i++) {
        t0 = load_now_us();
        sink ^= ComputeCRC32(buf, (int)sizeof(buf));
        uint64_t dt = load_now_us() - t0;
        sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
    }
    log_load("crc32", (int)sizeof(buf), iters, sum, mn, mx);
    {
        unsigned int expected = ComputeCRC32((const unsigned char *)"123456789", 9);
        if (expected != 0xcbf43926u) ok = 0;
    }
    t0 = load_now_us(); sink ^= ComputeMD5(buf, (int)sizeof(buf))[0]; (void)t0;
    sum = 0; mn = ~0ULL; mx = 0;
    for (int i = 0; i < iters; i++) {
        t0 = load_now_us();
        sink ^= ComputeMD5(buf, (int)sizeof(buf))[0];
        uint64_t dt = load_now_us() - t0;
        sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
    }
    log_load("md5", (int)sizeof(buf), iters, sum, mn, mx);
    sum = 0; mn = ~0ULL; mx = 0;
    for (int i = 0; i < iters; i++) {
        t0 = load_now_us();
        sink ^= ComputeSHA1(buf, (int)sizeof(buf))[0];
        uint64_t dt = load_now_us() - t0;
        sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
    }
    log_load("sha1", (int)sizeof(buf), iters, sum, mn, mx);
    sum = 0; mn = ~0ULL; mx = 0;
    for (int i = 0; i < iters; i++) {
        t0 = load_now_us();
        sink ^= ComputeSHA256(buf, (int)sizeof(buf))[0];
        uint64_t dt = load_now_us() - t0;
        sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
    }
    log_load("sha256", (int)sizeof(buf), iters, sum, mn, mx);

    /* DEFLATE compress/decompress */
    int comp_size = 0;
    unsigned char *comp = CompressData(buf, (int)sizeof(buf), &comp_size);
    if (!comp || comp_size <= 0 || comp_size > (int)sizeof(comp_copy)) {
        ok = 0;
    } else {
        memcpy(comp_copy, comp, (size_t)comp_size);
        MemFree(comp);
    }
    sum = 0; mn = ~0ULL; mx = 0;
    for (int i = 0; i < iters; i++) {
        int csz = 0;
        t0 = load_now_us();
        unsigned char *c = CompressData(buf, (int)sizeof(buf), &csz);
        uint64_t dt = load_now_us() - t0;
        sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
        if (!c || csz <= 0) ok = 0;
        if (c) MemFree(c);
    }
    log_load("deflate_compress", (int)sizeof(buf), iters, sum, mn, mx);
    if (comp_size > 0) {
        int dsz = 0;
        unsigned char *d = DecompressData(comp_copy, comp_size, &dsz);
        if (!d || dsz != (int)sizeof(buf) || memcmp(d, buf, sizeof(buf)) != 0) ok = 0;
        if (d) MemFree(d);
        sum = 0; mn = ~0ULL; mx = 0;
        for (int i = 0; i < iters; i++) {
            int outsz = 0;
            t0 = load_now_us();
            unsigned char *u = DecompressData(comp_copy, comp_size, &outsz);
            uint64_t dt = load_now_us() - t0;
            sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
            if (!u || outsz != (int)sizeof(buf)) ok = 0;
            if (u) MemFree(u);
        }
        log_load("deflate_decompress", (int)sizeof(buf), iters, sum, mn, mx);
    }

    /* Base64 encode/decode */
    int b64_size = 0;
    {
        char *e = EncodeDataBase64(buf, (int)sizeof(buf), &b64_size);
        if (!e || b64_size <= 0 || b64_size > (int)sizeof(b64)) {
            ok = 0;
        } else {
            memcpy(b64, e, (size_t)b64_size);
            MemFree(e);
        }
    }
    sum = 0; mn = ~0ULL; mx = 0;
    for (int i = 0; i < iters; i++) {
        int osz = 0;
        t0 = load_now_us();
        char *e = EncodeDataBase64(buf, (int)sizeof(buf), &osz);
        uint64_t dt = load_now_us() - t0;
        sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
        if (!e) ok = 0;
        if (e) MemFree(e);
    }
    log_load("base64_encode", (int)sizeof(buf), iters, sum, mn, mx);
    if (b64_size > 0) {
        int dsz = 0;
        unsigned char *d = DecodeDataBase64(b64, &dsz);
        if (!d || dsz != (int)sizeof(buf) || memcmp(d, buf, sizeof(buf)) != 0) ok = 0;
        if (d) MemFree(d);
        sum = 0; mn = ~0ULL; mx = 0;
        for (int i = 0; i < iters; i++) {
            int osz = 0;
            t0 = load_now_us();
            unsigned char *u = DecodeDataBase64(b64, &osz);
            uint64_t dt = load_now_us() - t0;
            sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
            if (!u || osz != (int)sizeof(buf)) ok = 0;
            if (u) MemFree(u);
        }
        log_load("base64_decode", (int)sizeof(buf), iters, sum, mn, mx);
    }

    /* Directory listing (ux0 user dir) */
    {
        FilePathList l = LoadDirectoryFiles(v2d_user_dir());
        int count = (int)l.count;
        UnloadDirectoryFiles(l);
        if (count <= 0) ok = 0;
        sum = 0; mn = ~0ULL; mx = 0;
        for (int i = 0; i < iters; i++) {
            t0 = load_now_us();
            l = LoadDirectoryFiles(v2d_user_dir());
            uint64_t dt = load_now_us() - t0;
            sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
            if (l.count == 0) ok = 0;
            UnloadDirectoryFiles(l);
        }
        log_load("dir_list", count, iters, sum, mn, mx);
    }

    /* File save/load 64 KiB */
    char path[256];
    snprintf(path, sizeof(path), "%s/bench_io.bin", v2d_user_dir());
    sum = 0; mn = ~0ULL; mx = 0;
    for (int i = 0; i < iters; i++) {
        t0 = load_now_us();
        bool saved = SaveFileData(path, buf, (int)sizeof(buf));
        uint64_t dt = load_now_us() - t0;
        sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
        if (!saved) ok = 0;
    }
    log_load("file_save", (int)sizeof(buf), iters, sum, mn, mx);
    sum = 0; mn = ~0ULL; mx = 0;
    for (int i = 0; i < iters; i++) {
        int sz = 0;
        t0 = load_now_us();
        unsigned char *d = LoadFileData(path, &sz);
        uint64_t dt = load_now_us() - t0;
        sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
        if (!d || sz != (int)sizeof(buf) || memcmp(d, buf, sizeof(buf)) != 0) ok = 0;
        if (d) UnloadFileData(d);
    }
    log_load("file_load", (int)sizeof(buf), iters, sum, mn, mx);
    FileRemove(path);

    /* ExportDataAsCode 4 KiB */
    unsigned char small[4096];
    for (int i = 0; i < (int)sizeof(small); i++) small[i] = (unsigned char)(i * 13 ^ 0x5A);
    snprintf(path, sizeof(path), "%s/bench_data.h", v2d_user_dir());
    sum = 0; mn = ~0ULL; mx = 0;
    for (int i = 0; i < iters; i++) {
        t0 = load_now_us();
        bool ex = ExportDataAsCode(small, (int)sizeof(small), path);
        uint64_t dt = load_now_us() - t0;
        sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
        if (!ex) ok = 0;
    }
    log_load("export_code", (int)sizeof(small), iters, sum, mn, mx);
    {
        char *txt = LoadFileText(path);
        if (!txt || strstr(txt, "DataAsCode exporter v1.0") == NULL) ok = 0;
        UnloadFileText(txt);
    }
    FileRemove(path);
    TraceLog(LOG_INFO, "BENCH loadcheck ok=%d", ok);
}

#if BENCH_EFFECT_ONLY
static int effect_only_route(void)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/bench_route.txt", v2d_user_dir());
    int route = 11;
    char *txt = LoadFileText(path);
    if (txt) {
        int v = atoi(txt);
        if (v >= 11 && v <= 23) route = v;
        UnloadFileText(txt);
    }
    return route;
}
#endif

int main(void)
{
    InitWindow(960, 544, "v2d bench suite");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    probe_clocks();
#if !BENCH_EFFECT_ONLY
    probe_pacing();
#endif

    init_text_lines();
    init_textures();
    SetRandomSeed(12345);

    /* All windows run under SetTargetFPS(60)/vblank pacing so wall fps is the
     * shipped frame rate; draw_avg_us is the CPU record time (independent of pacing)
     * and shows headroom when the route is faster than 60 fps. */
#if BENCH_EFFECT_ONLY
    {
        static const char *k_effect_routes[13] = {
            "effect_none", "effect_scanlines", "effect_vignette", "effect_crt",
            "effect_desaturate", "effect_pixelate", "effect_chain",
            "effect_crt_lowres", "grade", "transition_fade", "transition_dissolve",
            "transition_wipe", "custom_shader",
        };
        init_effect_bench();
        int route = effect_only_route();
        s_route = route;
        run_window(k_effect_routes[route - 11], 960 * 544, 0, MEASURE_FRAMES, 1);
    }
#else
    s_route = 0;
    run_window("bunnymark", 1000, 1, MEASURE_FRAMES, 1);
    run_window("bunnymark", 5000, 1, MEASURE_FRAMES, 1);
    run_window("bunnymark", 10000, 1, MEASURE_FRAMES, 1);
    run_window("bunnymark", 20000, 1, MEASURE_FRAMES, 1);
    run_window("bunnymark_rot0", 5000, 0, MEASURE_FRAMES, 1);

    s_route = 1;
    run_window("shapes", 900, 0, MEASURE_FRAMES, 1);
    s_route = 7;
    run_window("shapes_circle", 500, 0, MEASURE_FRAMES, 1);
    s_route = 8;
    run_window("shapes_line", 200, 0, MEASURE_FRAMES, 1);
    s_route = 9;
    run_window("shapes_rrect", 100, 0, MEASURE_FRAMES, 1);
    s_route = 10;
    run_window("shapes_tri", 100, 0, MEASURE_FRAMES, 1);

    s_route = 2;
    run_window("text", 20, 0, MEASURE_FRAMES, 1);

    s_route = 3;
    run_window("blit_opaque", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 4;
    run_window("blit_alpha", 960 * 544, 0, MEASURE_FRAMES, 1);

    init_effect_bench();
    s_route = 11;
    run_window("effect_none", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 12;
    run_window("effect_scanlines", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 13;
    run_window("effect_vignette", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 14;
    run_window("effect_crt", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 15;
    run_window("effect_desaturate", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 16;
    run_window("effect_pixelate", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 17;
    run_window("effect_chain", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 18;
    run_window("effect_crt_lowres", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 19;
    run_window("grade", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 20;
    run_window("transition_fade", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 21;
    run_window("transition_dissolve", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 22;
    run_window("transition_wipe", 960 * 544, 0, MEASURE_FRAMES, 1);
    s_route = 23;
    run_window("custom_shader", 960 * 544, 0, MEASURE_FRAMES, 1);

    s_route = 5;
    init_audio_bench();
    run_window("audio_mix", 4, 0, MEASURE_FRAMES, 1);
    cleanup_audio_bench();

    s_route = 6;
    run_window("input_queries", 1000, 0, MEASURE_FRAMES, 1);

    run_load_bench();
#endif

    V2dStats st;
    V2dMemoryStats mem;
    v2d_stats(&st);
    v2d_memory_stats(&mem);
    TraceLog(LOG_INFO,
             "BENCH final draws=%u vertices=%u tex_live=%u tex_bytes=%u cdram=%u/%u main=%u/%u fonts=%u pages=%u build=%s",
             st.draws, st.vertices, st.textures_live, st.texture_bytes, mem.cdram_used,
             mem.cdram_total, mem.main_used, mem.main_total, st.text_fonts, st.text_pages,
             v2d_build_id());
    if (IsRenderTextureValid(s_effect_rt)) UnloadRenderTexture(s_effect_rt);
    if (IsRenderTextureValid(s_effect_rt2)) UnloadRenderTexture(s_effect_rt2);
    if (IsRenderTextureValid(s_effect_rt_to)) UnloadRenderTexture(s_effect_rt_to);
    if (IsRenderTextureValid(s_effect_rt_lo)) UnloadRenderTexture(s_effect_rt_lo);
    if (IsRenderTextureValid(s_effect_rt_lo2)) UnloadRenderTexture(s_effect_rt_lo2);
    if (IsShaderValid(s_custom_shader)) UnloadShader(s_custom_shader);
    UnloadTexture(s_bunny_tex);
    UnloadTexture(s_blit_tex);
    if (s_blit_alpha_tex.id) UnloadTexture(s_blit_alpha_tex);
#if defined(V2D_VITAGPROF) && V2D_VITAGPROF
    gprof_stop("ux0:/data/VITD00001/gmon.out", 1);
#endif
    CloseWindow();
    return 0;
}
