/* S06-T0 spike: A8 atlas upload layout + mask shader sampling on hardware.
 * Draws the same asymmetric coverage pattern with two candidate A8 formats:
 *   left  quad: U8_R111 (coverage in .a, rgb = 1), tint (255,0,0,128)
 *   right quad: U8_R000 (coverage in .a, rgb = 0), tint white
 * Pattern quadrants: TL=255, TR=128, BL=64, BR=64.
 */
#include <raylib.h>
#include <v2d.h>
#include "v2d_draw.h"
#include "v2d_vita_internal.h"

#include <psp2/kernel/processmgr.h>

static uint8_t s_pattern[256 * 256];

static void build_pattern(void)
{
    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 256; x++) {
            uint8_t cov;
            if (y < 128) cov = (x < 128) ? 255 : 128;
            else cov = 64;
            s_pattern[y * 256 + x] = cov;
        }
    }
}

int main(void)
{
    InitWindow(960, 544, "v2d text spike");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);
    build_pattern();

    uint32_t tex_r111 = v2d__vita_texture_create_a8(s_pattern, 256, 256, 1, 1);
    uint32_t tex_r000 = v2d__vita_texture_create_a8(s_pattern, 256, 256, 1, 2);
    TraceLog(LOG_INFO, "spike: A8 textures U8_R111=0x%08X U8_R000=0x%08X", (unsigned)tex_r111,
             (unsigned)tex_r000);

    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(BLACK);
        v2d__draw_mask_quad(tex_r111, 0.0f, 0.0f, 480.0f, 512.0f, (Color){ 255, 0, 0, 128 });
        v2d__draw_mask_quad(tex_r000, 480.0f, 0.0f, 480.0f, 512.0f, WHITE);
        EndDrawing();
    }

    v2d__vita_texture_unload(tex_r111);
    v2d__vita_texture_unload(tex_r000);
    v2d_request_close();
    CloseWindow();
    return 0;
}
