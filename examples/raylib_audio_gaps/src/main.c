#include <raylib.h>
#include <v2d.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <psp2/kernel/processmgr.h>

unsigned int _newlib_heap_size_user = 64u * 1024u * 1024u;
const unsigned int sceUserMainThreadStackSize = 1u * 1024u * 1024u;

static int g_pass;
static int g_fail;

static void check(const char *name, int ok)
{
    if (ok) {
        g_pass++;
        TraceLog(LOG_INFO, "AUDIOGAPS PASS %s", name);
    } else {
        g_fail++;
        TraceLog(LOG_ERROR, "AUDIOGAPS FAIL %s", name);
    }
}

static int s_cb_calls;
static unsigned s_cb_phase;

static void cb_tone_440(void *buffer, unsigned int frames)
{
    float *out = (float *)buffer;
    s_cb_calls++;
    for (unsigned int i = 0; i < frames; i++) {
        out[i] = 0.35f * sinf(2.0f * 3.14159265358979f * 440.0f * (float)s_cb_phase / 48000.0f);
        s_cb_phase++;
    }
}

static float s_lp[2];
static int s_proc_calls;

static void proc_lpf(void *buffer, unsigned int frames)
{
    float *out = (float *)buffer;
    for (unsigned int i = 0; i < frames; i++) {
        for (int c = 0; c < 2; c++) {
            s_lp[c] += 0.15f * (out[i * 2 + c] - s_lp[c]);
            out[i * 2 + c] = s_lp[c];
        }
    }
    s_proc_calls++;
}

static int s_mixed_calls;

static void proc_mixed_half(void *buffer, unsigned int frames)
{
    float *out = (float *)buffer;
    for (unsigned int i = 0; i < frames * 2u; i++) out[i] *= 0.5f;
    s_mixed_calls++;
}

static Wave make_wave(void *data, unsigned frames, unsigned rate, unsigned size, unsigned ch)
{
    Wave w;
    memset(&w, 0, sizeof(w));
    w.data = data;
    w.frameCount = frames;
    w.sampleRate = rate;
    w.sampleSize = size;
    w.channels = ch;
    return w;
}

int main(void)
{
    InitWindow(960, 544, "v2d raylib_audio_gaps");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    SetAudioPoolSize(1024 * 1024);
    InitAudioDevice();
    check("audio_device", IsAudioDeviceReady());

    const char *dir = v2d_user_dir();
    char path[256];

    /* ---- S15-T0: wave utilities and exports ---- */
    uint8_t u8[4] = { 128, 192, 64, 255 };
    Wave w8 = make_wave(u8, 4, 8000, 8, 1);
    float *smp = LoadWaveSamples(w8);
    check("wave_samples_u8", smp != NULL && fabsf(smp[0]) < 1e-6f && fabsf(smp[1] - 0.5f) < 1e-6f &&
                                 fabsf(smp[2] + 0.5f) < 1e-6f);
    UnloadWaveSamples(smp);

    Wave fmt = WaveCopy(w8);
    WaveFormat(&fmt, 16000, 16, 2);
    check("wave_format", fmt.frameCount == 8 && fmt.sampleRate == 16000 && fmt.sampleSize == 16 &&
                             fmt.channels == 2 && ((short *)fmt.data)[2] == 8191);
    WaveCrop(&fmt, 1, 5);
    check("wave_crop", fmt.frameCount == 4 && ((short *)fmt.data)[0] == 8191);
    UnloadWave(fmt);

    int16_t pcm[128];
    for (int i = 0; i < 128; i++) pcm[i] = 1000;
    Wave wave = make_wave(pcm, 128, 48000, 16, 1);
    snprintf(path, sizeof(path), "%s/audio_gaps_export.wav", dir);
    check("export_wav", ExportWave(wave, path));
    Wave back = LoadWave(path);
    check("export_wav_roundtrip", IsWaveValid(back) && back.frameCount == 128 &&
                                      memcmp(back.data, pcm, sizeof(pcm)) == 0);
    UnloadWave(back);

    float f32[2] = { 0.25f, -0.5f };
    Wave wf = make_wave(f32, 2, 48000, 32, 1);
    snprintf(path, sizeof(path), "%s/audio_gaps_export_f32.wav", dir);
    check("export_wav_f32", ExportWave(wf, path));
    snprintf(path, sizeof(path), "%s/audio_gaps_code.h", dir);
    check("export_wave_code", ExportWaveAsCode(wave, path));

    /* ---- S15-T1: UpdateSound + pool ---- */
    Sound snd = LoadSoundFromWave(wave);
    Sound alias = LoadSoundAlias(snd);
    check("sound_alias", IsSoundValid(snd) && IsSoundValid(alias));
    PlaySound(snd);
    int16_t upd[128];
    for (int i = 0; i < 128; i++) upd[i] = 2000;
    UpdateSound(snd, upd, 128);
    check("update_sound", !IsSoundPlaying(snd) && IsSoundValid(alias));
    PlaySound(alias);

    /* ---- S15-T2: callback stream, push stream, processors ---- */
    AudioStream tone = LoadAudioStream(48000, 32, 1);
    check("stream_callback_32f_valid", IsAudioStreamValid(tone) && tone.sampleSize == 32);
    SetAudioStreamCallback(tone, cb_tone_440);
    check("stream_callback_set", !IsAudioStreamProcessed(tone));
    PlayAudioStream(tone);

    AudioStream push = LoadAudioStream(48000, 16, 1);
    int16_t tonebuf[512];
    for (int i = 0; i < 512; i++) tonebuf[i] = 1000;
    UpdateAudioStream(push, tonebuf, 512);
    check("stream_push_16_valid", IsAudioStreamValid(push));
    StopAudioStream(push);

    Music mus = LoadMusicStream("audio_gaps/tone.wav");
    check("music_load", IsMusicValid(mus));
    if (IsMusicValid(mus)) {
        SetMusicVolume(mus, 0.6f);
        PlayMusicStream(mus);
        AttachAudioStreamProcessor(mus.stream, proc_lpf);
    }

    int frame_checks_done = 0;
    for (int frame = 0; frame < 240 && !WindowShouldClose(); frame++) {
        if (IsMusicValid(mus)) UpdateMusicStream(mus);

        if (frame == 30) {
            check("callback_ran", s_cb_calls > 0);
            check("stream_processor_ran", s_proc_calls > 0);
        }
        if (frame == 60) {
            AttachAudioMixedProcessor(proc_mixed_half);
        }
        if (frame == 90) {
            check("mixed_processor_ran", s_mixed_calls > 0);
            DetachAudioMixedProcessor(proc_mixed_half);
            if (IsMusicValid(mus)) {
                DetachAudioStreamProcessor(mus.stream, proc_lpf);
                StopMusicStream(mus);
            }
            StopAudioStream(tone);
            SetAudioStreamCallback(tone, NULL);
            check("callback_detached", IsAudioStreamProcessed(tone));
            StopAudioStream(push);
            frame_checks_done = 1;
        }
        if (frame == 150) {
            TakeScreenshot("audio_gaps.png");
            TraceLog(LOG_INFO, "AUDIOGAPS screenshot requested");
        }

        V2dAudioStats st;
        v2d_audio_stats(&st);
        BeginDrawing();
        ClearBackground((Color){ 16, 16, 24, 255 });
        DrawText("v2d S15 AUDIO GAPS", 24, 28, 32, RAYWHITE);
        DrawText(TextFormat("PASS %d  FAIL %d%s", g_pass, g_fail, frame_checks_done ? "" : " (running)"),
                 24, 80, 24, g_fail ? RED : GREEN);
        DrawText(TextFormat("callbacks %d  lpf %d  mixed %d", s_cb_calls, s_proc_calls, s_mixed_calls),
                 24, 130, 20, SKYBLUE);
        DrawText(TextFormat("buffers %u  xruns %u  clipped %u", st.buffers, st.xruns, (unsigned)st.clipped),
                 24, 170, 20, LIGHTGRAY);
        DrawText(TextFormat("underruns stream %u  music %u", st.stream_underruns, st.music_underruns),
                 24, 210, 20, LIGHTGRAY);
        DrawText(TextFormat("voices %u  mem %u/%u", st.voices_active, st.mem_used, st.mem_peak),
                 24, 250, 20, LIGHTGRAY);
        DrawText("440 Hz callback tone + LPF music, then mixed half gain",
                 24, 320, 18, YELLOW);
        EndDrawing();
    }

    StopAudioStream(tone);
    SetAudioStreamCallback(tone, NULL);
    UnloadAudioStream(tone);
    StopAudioStream(push);
    UnloadAudioStream(push);
    if (IsMusicValid(mus)) UnloadMusicStream(mus);
    UnloadSoundAlias(alias);
    UnloadSound(snd);

    V2dAudioStats st;
    v2d_audio_stats(&st);
    check("stats_zero_xruns", st.xruns == 0);
    check("stats_zero_underruns", st.stream_underruns == 0 && st.music_underruns == 0);
    check("stats_zero_clipped", st.clipped == 0);
    check("stats_voices_idle", st.voices_active == 0);
    check("stats_live_zero", st.streams_live == 0 && st.music_live == 0 && st.sounds_live == 0);
    TraceLog(LOG_INFO,
             "AUDIOGAPS stats buffers=%u frames=%u xruns=%u errors=%u stream_underruns=%u "
             "music_underruns=%u clipped=%u mem=%u/%u",
             st.buffers, st.frames, st.xruns, st.output_errors, st.stream_underruns,
             st.music_underruns, (unsigned)st.clipped, st.mem_used, st.mem_peak);
    TraceLog(LOG_INFO, "AUDIOGAPS SUMMARY pass=%d fail=%d", g_pass, g_fail);

    CloseAudioDevice();
    v2d_request_close();
    CloseWindow();
    TraceLog(LOG_INFO, "AUDIOGAPS shutdown complete");
    return g_fail ? 1 : 0;
}
