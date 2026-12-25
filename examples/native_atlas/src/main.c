/* S10 native example: v2d_atlas packing + v2d_draw_sprites. */
#include <raylib.h>
#include <v2d.h>
#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d native atlas");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    V2dAtlas *atlas = v2d_atlas_create(256, 256, 2, 64);
    V2dAtlasEntry entries[16];
    int n = 0;
    for (int i = 0; i < 16; i++) {
        if (v2d_atlas_add(atlas, 48, 48, &entries[n]) == 1) n++;
    }
    int finalized = v2d_atlas_finalize(atlas);
    TraceLog(LOG_INFO, "native_atlas: packed=%d finalized=%d count=%d entries=%s", n, finalized,
             v2d_atlas_count(atlas), v2d_atlas_entries(atlas) ? "ok" : "null");

    Image img = GenImageColor(256, 256, (Color){ 0, 0, 0, 0 });
    for (int i = 0; i < n; i++) {
        Color c = { (unsigned char)(40 + i * 13), (unsigned char)(200 - i * 9),
                    (unsigned char)(80 + i * 10), 255 };
        ImageDrawRectangle(&img, entries[i].x, entries[i].y, entries[i].w, entries[i].h, c);
    }
    Texture2D tex = LoadTextureFromImage(img);
    UnloadImage(img);

    V2dSprite sprites[16];
    for (int i = 0; i < n; i++) {
        int col = i % 4;
        int row = i / 4;
        sprites[i].source = (Rectangle){ (float)entries[i].x, (float)entries[i].y,
                                         (float)entries[i].w, (float)entries[i].h };
        sprites[i].position = (Vector2){ 200.0f + col * 160.0f, 160.0f + row * 110.0f };
        sprites[i].rotation = (float)(i * 15);
        sprites[i].scale = 1.25f;
        sprites[i].tint = WHITE;
    }
    v2d_atlas_free(atlas);

    for (int frame = 0; frame < 300 && !WindowShouldClose(); frame++) {
        if (frame % 60 == 0) {
            V2dStats st;
            v2d_stats(&st);
            TraceLog(LOG_INFO,
                     "native_atlas: frame=%d fps=%d draws=%u vertices=%u textures=%u bytes=%u",
                     frame, GetFPS(), st.draws, st.vertices, st.textures_live, st.texture_bytes);
        }
        BeginDrawing();
        ClearBackground((Color){ 18, 20, 30, 255 });
        v2d_draw_sprites(tex, sprites, n);
        DrawText("v2d atlas: 16 packed sprites (v2d_atlas_*)", 20, 20, 20, RAYWHITE);
        DrawFPS(10, 508);
        EndDrawing();
    }
    UnloadTexture(tex);
    CloseWindow();
    return 0;
}
