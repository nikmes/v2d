#include "v2d.h"

#include <stdio.h>

void v2d_prof_draw_hud(int x, int y)
{
    V2dProfStats st;
    v2d_prof_get_stats(&st);
    const V2dProfSpanStats *fr = &st.span[V2D_PROF_SPAN_FRAME];
    const V2dProfSpanStats *rec = &st.span[V2D_PROF_SPAN_RECORD];
    const V2dProfSpanStats *sub = &st.span[V2D_PROF_SPAN_SUBMIT];
    const V2dProfSpanStats *wait = &st.span[V2D_PROF_SPAN_WAIT];
    const V2dProfSpanStats *mix = &st.span[V2D_PROF_SPAN_AUDIO_MIX];
    const V2dProfSpanStats *inp = &st.span[V2D_PROF_SPAN_INPUT];
    DrawRectangle(x, y, 340, 78, (Color){ 0, 0, 0, 200 });
    DrawText(TextFormat("FPS %d  PROF %s  frame %u", GetFPS(), st.enabled ? "ON" : "OFF",
                        st.frame),
             x + 6, y + 4, 14, RAYWHITE);
    DrawText(TextFormat("frame %.2f  rec %.2f  sub %.2f  wait %.2f ms",
                        (double)fr->avg_us / 1000.0, (double)rec->avg_us / 1000.0,
                        (double)sub->avg_us / 1000.0, (double)wait->avg_us / 1000.0),
             x + 6, y + 22, 14, SKYBLUE);
    DrawText(TextFormat("audio mix %.2f/%.2f ms  input %.3f ms",
                        (double)mix->avg_us / 1000.0, (double)mix->max_us / 1000.0,
                        (double)inp->avg_us / 1000.0),
             x + 6, y + 40, 14, LIGHTGRAY);
    DrawText("avg spans; audio mix = avg/max; dev overlay", x + 6, y + 58, 12, GRAY);
}
