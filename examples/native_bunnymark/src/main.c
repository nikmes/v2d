/* S10 native example: sprite throughput benchmark (v2d_draw_sprites). */
#include <raylib.h>
#include <v2d.h>
#include <stdlib.h>
#include <math.h>
#include <psp2/kernel/processmgr.h>

#define MAX_BUNNIES 20000

typedef struct Bunny {
    float x, y;
    float vx, vy;
    float rot;
    Color color;
} Bunny;

static Bunny s_bunnies[MAX_BUNNIES];
static V2dSprite s_sprites[MAX_BUNNIES];
static const int s_counts[] = { 1000, 5000, 10000, 20000 };

static void spawn(int count)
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

int main(void)
{
    InitWindow(960, 544, "v2d native bunnymark");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    Texture2D tex = LoadTexture("app0:assets/bunny.png");
    if (!IsTextureValid(tex)) {
        Image img = GenImageColor(32, 32, RAYWHITE);
        tex = LoadTextureFromImage(img);
        UnloadImage(img);
    }
    int count_index = 1; /* start at 5000 */
    int count = s_counts[count_index];
    spawn(count);

    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        float dt = GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;
        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || GetTouchPointCount() > 0) {
            count_index = (count_index + 1) % 4;
            count = s_counts[count_index];
            spawn(count);
        }
        for (int i = 0; i < count; i++) {
            Bunny *b = &s_bunnies[i];
            b->x += b->vx * dt;
            b->y += b->vy * dt;
            b->rot += 60.0f * dt;
            if (b->x < 16.0f || b->x > 944.0f) b->vx = -b->vx;
            if (b->y < 16.0f || b->y > 528.0f) b->vy = -b->vy;
            if (b->x < 16.0f) b->x = 16.0f;
            if (b->x > 944.0f) b->x = 944.0f;
            if (b->y < 16.0f) b->y = 16.0f;
            if (b->y > 528.0f) b->y = 528.0f;
            V2dSprite *s = &s_sprites[i];
            s->source = (Rectangle){ 0.0f, 0.0f, 32.0f, 32.0f };
            s->position = (Vector2){ b->x, b->y };
            s->rotation = b->rot;
            s->scale = 0.75f;
            s->tint = b->color;
        }
        if (frame % 60 == 0) {
            V2dStats st;
            v2d_stats(&st);
            TraceLog(LOG_INFO,
                     "native_bunnymark: frame=%d count=%d fps=%d draws=%u vertices=%u tex=%u/%u sw=%u/%u",
                     frame, count, GetFPS(), st.draws, st.vertices, st.textures_live,
                     st.texture_bytes, st.texture_switches, st.program_switches);
        }

        BeginDrawing();
        ClearBackground((Color){ 18, 20, 30, 255 });
        v2d_draw_sprites(tex, s_sprites, count);
        DrawText(TextFormat("bunnies: %d  (SPACE/touch cycles 1k/5k/10k/20k)", count), 10, 10, 20,
                 RAYWHITE);
        DrawFPS(10, 36);
        EndDrawing();
    }

    V2dStats st;
    v2d_stats(&st);
    TraceLog(LOG_INFO, "native_bunnymark: final count=%d draws=%u vertices=%u textures=%u bytes=%u",
             count, st.draws, st.vertices, st.textures_live, st.texture_bytes);
    UnloadTexture(tex);
    CloseWindow();
    return 0;
}
