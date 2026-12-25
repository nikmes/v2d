#include "v2d.h"
#include "v2d_audio.h"
#include "v2d_font.h"
#include "v2d_gfx.h"
#include "v2d_gfx_texture.h"
#include "v2d_vita_internal.h"

#include <string.h>

void v2d_stats(V2dStats *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    V2dGfxStats gs;
    memset(&gs, 0, sizeof(gs));
    v2d__gxm_stats_snapshot(&gs);
    out->frames = gs.frames;
    out->draws = gs.draw_calls;
    out->vertices = gs.vertices;
    out->commands = gs.commands;
    v2d__gfx_state_switch_stats(&out->texture_switches, &out->program_switches);

    V2dGfxTextureStats ts;
    memset(&ts, 0, sizeof(ts));
    v2d__gfx_texture_stats(&ts);
    out->textures_live = ts.live;
    out->texture_bytes = ts.bytes;
    out->texture_peak_bytes = ts.peak_bytes;

    uint32_t fonts = 0, glyphs = 0, pages = 0, bytes = 0;
    v2d__font_stats(&fonts, &glyphs, &pages, &bytes);
    out->text_fonts = fonts;
    out->text_glyphs = glyphs;
    out->text_pages = pages;
    out->text_bytes = bytes;

    V2dAudioStats as;
    memset(&as, 0, sizeof(as));
    v2d_audio_stats(&as);
    out->audio_buffers = as.buffers;
    out->audio_voices = as.voices_active;
    out->audio_xruns = as.xruns;
}

void v2d_texture_get_stats(V2dTextureStats *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    V2dGfxTextureStats ts;
    memset(&ts, 0, sizeof(ts));
    v2d__gfx_texture_stats(&ts);
    out->live = ts.live;
    out->bytes = ts.bytes;
    out->peak_bytes = ts.peak_bytes;
    out->created = ts.created;
    out->freed = ts.freed;
}

void v2d_memory_stats(V2dMemoryStats *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    v2d__gxm_pool_usage(&out->cdram_used, &out->cdram_peak, &out->cdram_total,
                        &out->main_used, &out->main_peak, &out->main_total);
    V2dAudioStats as;
    memset(&as, 0, sizeof(as));
    v2d_audio_stats(&as);
    out->audio_used = as.mem_used;
    out->audio_peak = as.mem_peak;
    out->audio_total = 0;
}
