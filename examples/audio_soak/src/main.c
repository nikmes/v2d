/* S09 example: 5-minute (18000 frame) streaming soak: looped OGG music, periodic
 * click SFX, UpdateMusicStream every frame, stats logged every 10 s. */
#include <raylib.h>
#include <v2d.h>
#include <psp2/kernel/processmgr.h>

static void log_soak(int frame, Music m)
{
    V2dAudioStats st;
    v2d_audio_stats(&st);
    TraceLog(LOG_INFO,
             "audio_soak: frame=%d fps=%d playing=%d played=%.3f/%.3f stats sounds=%u voices=%u buffers=%u mix_us avg/max=%u/%u xruns=%u errors=%u reopens=%u stolen=%u music_live=%u underruns=%u decode_errors=%u mem=%u/%u music_mem=%u/%u",
             frame, GetFPS(), IsMusicStreamPlaying(m), GetMusicTimePlayed(m),
             GetMusicTimeLength(m), st.sounds_live, st.voices_active, st.buffers, st.mix_us_avg,
             st.mix_us_max, st.xruns, st.output_errors, st.reopens, st.stolen, st.music_live,
             st.music_underruns, st.decode_errors, st.mem_used, st.mem_peak, st.music_mem_used,
             st.music_mem_peak);
}

int main(void)
{
    InitWindow(960, 544, "v2d audio soak");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    InitAudioDevice();
    TraceLog(LOG_INFO, "audio_soak: InitAudioDevice ready=%d", IsAudioDeviceReady());
    if (!IsAudioDeviceReady()) {
        v2d_request_close();
        CloseWindow();
        return 1;
    }
    Music m = LoadMusicStream("app0:assets/tone48k_s16_mono.ogg");
    Sound click = LoadSound("app0:assets/click.wav");
    TraceLog(LOG_INFO,
             "audio_soak: loaded music valid=%d frames=%u rate=%u ch=%u looping=%d length=%.3f; click valid=%d frames=%u",
             IsMusicValid(m), m.frameCount, m.stream.sampleRate, m.stream.channels, m.looping,
             GetMusicTimeLength(m), IsSoundValid(click), click.frameCount);
    if (IsMusicValid(m)) PlayMusicStream(m);

    const Color bg = { 18, 20, 30, 255 };
    for (int frame = 0; frame < 18000 && !WindowShouldClose(); frame++) {
        UpdateMusicStream(m);
        if (frame > 0 && frame % 240 == 0) PlaySound(click);
        if (frame % 600 == 0) log_soak(frame, m);

        BeginDrawing();
        ClearBackground(bg);
        DrawText("v2d audio soak (300 s)", 20, 16, 24, RAYWHITE);
        DrawText(TextFormat("frame %d / 18000   fps %d   music playing=%d %.2f s",
                            frame, GetFPS(), IsMusicStreamPlaying(m), GetMusicTimePlayed(m)),
                 20, 56, 20, GRAY);
        EndDrawing();
    }

    log_soak(18000, m);
    StopMusicStream(m);
    UnloadMusicStream(m);
    UnloadSound(click);
    TraceLog(LOG_INFO, "audio_soak: unloaded (valid music=%d click=%d)", IsMusicValid(m),
             IsSoundValid(click));
    V2dAudioStats st;
    v2d_audio_stats(&st);
    TraceLog(LOG_INFO,
             "audio_soak: final buffers=%u mix_us avg/max=%u/%u xruns=%u errors=%u reopens=%u stolen=%u music_live=%u underruns=%u decode_errors=%u mem=%u/%u music_mem=%u/%u",
             st.buffers, st.mix_us_avg, st.mix_us_max, st.xruns, st.output_errors, st.reopens,
             st.stolen, st.music_live, st.music_underruns, st.decode_errors, st.mem_used,
             st.mem_peak, st.music_mem_used, st.music_mem_peak);
    CloseAudioDevice();
    v2d_request_close();
    CloseWindow();
    return 0;
}
