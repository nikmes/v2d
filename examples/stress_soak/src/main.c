/* S11 5-minute mixed stress soak: animated sprites + text + periodic texture/RT/font
 * create/unload churn through fence-deferred frees; logs stats every 10 s. */
#include <raylib.h>
#include <v2d.h>
#include <stdio.h>
#include <psp2/kernel/processmgr.h>

#define SPRITES 1500
#define LINES 15

static Texture2D s_tex;
static V2dSprite s_sprites[SPRITES];
static float s_bx[SPRITES], s_by[SPRITES], s_vx[SPRITES], s_vy[SPRITES], s_rot[SPRITES];
static Color s_col[SPRITES];
static char s_lines[LINES][96];
static Texture2D s_churn_tex;
static RenderTexture2D s_churn_rt;
static Font s_churn_font;
static int s_churn_alive;

static void churn_create(void)
{
    Image img = GenImageColor(128, 128, (Color){ 40, 120, 200, 255 });
    ImageDrawCircleV(&img, (Vector2){ 64, 64 }, 40.0f, YELLOW);
    s_churn_tex = LoadTextureFromImage(img);
    UnloadImage(img);
    s_churn_rt = LoadRenderTexture(128, 128);
    s_churn_font = LoadFontEx("app0:assets/font.ttf", 16, NULL, 0);
    s_churn_alive = 1;
}

static void churn_free(void)
{
    if (!s_churn_alive) return;
    UnloadTexture(s_churn_tex);
    UnloadRenderTexture(s_churn_rt);
    UnloadFont(s_churn_font);
    s_churn_tex = (Texture2D){ 0 };
    s_churn_rt = (RenderTexture2D){ 0 };
    s_churn_font = (Font){ 0 };
    s_churn_alive = 0;
}

static void log_soak(int frame, int sprites)
{
    V2dStats st;
    V2dMemoryStats mem;
    v2d_stats(&st);
    v2d_memory_stats(&mem);
    TraceLog(LOG_INFO,
             "stress_soak: frame=%d fps=%d sprites=%d churn=%d draws=%u vertices=%u tex_live=%u tex_bytes=%u tex_peak=%u fonts=%u glyphs=%u pages=%u text_bytes=%u cdram=%u/%u main=%u/%u build=%s",
             frame, GetFPS(), sprites, s_churn_alive, st.draws, st.vertices, st.textures_live,
             st.texture_bytes, st.texture_peak_bytes, st.text_fonts, st.text_glyphs,
             st.text_pages, st.text_bytes, mem.cdram_used, mem.cdram_total, mem.main_used,
             mem.main_total, v2d_build_id());
}

int main(void)
{
    InitWindow(960, 544, "v2d stress soak");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    s_tex = LoadTexture("app0:assets/bunny.png");
    if (!IsTextureValid(s_tex)) {
        Image img = GenImageColor(32, 32, RAYWHITE);
        s_tex = LoadTextureFromImage(img);
        UnloadImage(img);
    }
    SetRandomSeed(2026);
    for (int i = 0; i < SPRITES; i++) {
        s_bx[i] = (float)GetRandomValue(20, 940);
        s_by[i] = (float)GetRandomValue(20, 520);
        s_vx[i] = (float)GetRandomValue(-200, 200);
        s_vy[i] = (float)GetRandomValue(-180, 180);
        s_rot[i] = (float)GetRandomValue(0, 359);
        s_col[i] = (Color){ (unsigned char)GetRandomValue(80, 240),
                            (unsigned char)GetRandomValue(80, 240),
                            (unsigned char)GetRandomValue(80, 240), 255 };
    }
    for (int i = 0; i < LINES; i++) {
        snprintf(s_lines[i], sizeof(s_lines[i]),
                 "stress line %02d: sprites + text + texture/RT/font churn 0123456789 abcdefghij",
                 i);
    }

    for (int frame = 0; frame < 18000 && !WindowShouldClose(); frame++) {
        if (frame % 600 == 0) log_soak(frame, SPRITES);
        if (frame % 600 == 100) churn_create();
        if (frame % 600 == 400) churn_free();

        float dt = GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;
        for (int i = 0; i < SPRITES; i++) {
            s_bx[i] += s_vx[i] * dt;
            s_by[i] += s_vy[i] * dt;
            s_rot[i] += 45.0f * dt;
            if (s_bx[i] < 12.0f || s_bx[i] > 948.0f) s_vx[i] = -s_vx[i];
            if (s_by[i] < 12.0f || s_by[i] > 532.0f) s_vy[i] = -s_vy[i];
            s_sprites[i].source = (Rectangle){ 0, 0, 32, 32 };
            s_sprites[i].position = (Vector2){ s_bx[i], s_by[i] };
            s_sprites[i].rotation = s_rot[i];
            s_sprites[i].scale = 0.6f;
            s_sprites[i].tint = s_col[i];
        }

        BeginDrawing();
        if (s_churn_alive && s_churn_rt.id) {
            BeginTextureMode(s_churn_rt);
            ClearBackground((Color){ 10, 40, 90, 255 });
            if (IsTextureValid(s_churn_tex)) DrawTexture(s_churn_tex, 0, 0, WHITE);
            EndTextureMode();
        }
        ClearBackground((Color){ 18, 20, 30, 255 });
        v2d_draw_sprites(s_tex, s_sprites, SPRITES);
        for (int i = 0; i < LINES; i++) {
            DrawTextEx(GetFontDefault(), s_lines[i], (Vector2){ 20.0f, 8.0f + i * 24.0f }, 18.0f,
                       1.0f, RAYWHITE);
        }
        if (s_churn_alive) {
            if (IsTextureValid(s_churn_tex))
                DrawTexturePro(s_churn_tex, (Rectangle){ 0, 0, 128, 128 },
                               (Rectangle){ 620, 300, 256, 256 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            if (s_churn_rt.id)
                DrawTexturePro(s_churn_rt.texture, (Rectangle){ 0, 0, 128, 128 },
                               (Rectangle){ 300, 300, 128, 128 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            if (IsFontValid(s_churn_font))
                DrawTextEx(s_churn_font, "churn font", (Vector2){ 620.0f, 250.0f }, 16.0f, 1.0f,
                           LIME);
        }
        DrawFPS(10, 508);
        EndDrawing();
    }

    churn_free();
    log_soak(18000, SPRITES);
    UnloadTexture(s_tex);
    V2dStats st;
    V2dMemoryStats mem;
    v2d_stats(&st);
    v2d_memory_stats(&mem);
    TraceLog(LOG_INFO,
             "stress_soak: final tex_live=%u tex_bytes=%u fonts=%u pages=%u cdram=%u main=%u build=%s",
             st.textures_live, st.texture_bytes, st.text_fonts, st.text_pages, mem.cdram_used,
             mem.main_used, v2d_build_id());
    CloseWindow();
    return 0;
}
