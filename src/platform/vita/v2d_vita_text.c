/*
 * v2d font/text platform layer: A8 atlas page provider and the embedded default font.
 */
#include "v2d_vita_internal.h"
#include "v2d_font.h"
#include "v2d_builtin_font.h"
#include "raylib.h"

#include <string.h>

static Font s_default_font;

static uint32_t provider_create_page(void *ctx, const uint8_t *pixels, int w, int h)
{
    (void)ctx;
    return v2d__vita_texture_create_a8(pixels, w, h, 1, 1);
}

static void provider_destroy_page(void *ctx, uint32_t handle)
{
    (void)ctx;
    v2d__vita_texture_unload(handle);
}

int v2d__text_init(void)
{
    V2dFontTexOps ops = { NULL, provider_create_page, provider_destroy_page };
    v2d__font_set_ops(&ops);
    memset(&s_default_font, 0, sizeof(s_default_font));

    int cps[256];
    int n = 0;
    for (int c = 0x20; c <= 0x7E; c++) cps[n++] = c;
    for (int c = 0xA0; c <= 0xFF; c++) cps[n++] = c;
    cps[n++] = 0x2588;
    cps[n++] = 0x2192;
    cps[n++] = 0x2665;
    cps[n++] = 0x2022;
    cps[n++] = 0x2605;
    cps[n++] = 0x2713;

    s_default_font = v2d__font_load_memory(".ttf", v2d_default_font_ttf,
                                           (int)v2d_default_font_ttf_size, 10, cps, n, 1,
                                           "default");
    if (!IsFontValid(s_default_font)) {
        TraceLog(LOG_ERROR, "FONT: default font failed to load");
        return -1;
    }
    return 0;
}

Font GetFontDefault(void)
{
    return s_default_font;
}

void v2d__text_shutdown(void)
{
    v2d__font_shutdown_all();
    memset(&s_default_font, 0, sizeof(s_default_font));
    uint32_t fonts = 0, glyphs = 0, pages = 0, bytes = 0;
    v2d__font_stats(&fonts, &glyphs, &pages, &bytes);
    TraceLog(LOG_INFO, "text: fonts=%u glyphs=%u pages=%u bytes=%u", fonts, glyphs, pages, bytes);
}
