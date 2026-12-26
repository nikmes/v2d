#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "v2d.h"
#include "v2d_audio.h"
#include "v2d_mixer.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

#define CHECK_NEAR(a, b, tol) CHECK(fabsf((float)(a) - (float)(b)) <= (tol))

/* Allocation counting around the mixer path (link with --wrap=malloc/calloc/realloc/free). */
extern void *__real_malloc(size_t size);
extern void *__real_calloc(size_t n, size_t size);
extern void *__real_realloc(void *p, size_t size);
extern void __real_free(void *p);
static int s_alloc_counting;
static int s_alloc_calls;

void *__wrap_malloc(size_t size)
{
    if (s_alloc_counting) s_alloc_calls++;
    return __real_malloc(size);
}
void *__wrap_calloc(size_t n, size_t size)
{
    if (s_alloc_counting) s_alloc_calls++;
    return __real_calloc(n, size);
}
void *__wrap_realloc(void *p, size_t size)
{
    if (s_alloc_counting) s_alloc_calls++;
    return __real_realloc(p, size);
}
void __wrap_free(void *p)
{
    if (s_alloc_counting) s_alloc_calls++;
    __real_free(p);
}

/* File I/O stub for LoadWave/LoadSound (the library declares these weak on the host). */
unsigned char *LoadFileData(const char *fileName, int *dataSize)
{
    if (dataSize) *dataSize = 0;
    if (!fileName) return NULL;
    FILE *f = fopen(fileName, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0) {
        fclose(f);
        return NULL;
    }
    unsigned char *buf = (unsigned char *)__real_malloc((size_t)size);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    if (got != (size_t)size) {
        __real_free(buf);
        return NULL;
    }
    if (dataSize) *dataSize = (int)size;
    return buf;
}

void UnloadFileData(unsigned char *data)
{
    __real_free(data);
}

/* Host stub: there is no platform audio device in the host test. */
const V2dAudioPlatformOps *v2d__platform_audio_ops(void)
{
    return NULL;
}

static unsigned char s_block[4 * 1024 * 1024];
static unsigned char s_small_block[64];
static int16_t s_out[4096 * 2];

static void reset_audio(void)
{
    v2d__audio_core_attach(s_block, sizeof(s_block));
}

static unsigned char *load_fixture(const char *name, int *size_out)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/audio/%s", V2D_FIXTURE_DIR, name);
    return LoadFileData(path, size_out);
}

static Wave wave_view(const int16_t *pcm, unsigned frames, unsigned rate, unsigned channels)
{
    Wave w;
    w.frameCount = frames;
    w.sampleRate = rate;
    w.sampleSize = 16;
    w.channels = channels;
    w.data = (void *)pcm;
    return w;
}

static int s16_round(float v)
{
    long s = lrintf(v);
    if (s > 32767) s = 32767;
    if (s < -32768) s = -32768;
    return (int)s;
}

static void render(int frames)
{
    memset(s_out, 0x7f, sizeof(int16_t) * (size_t)frames * 2u);
    v2d__audio_process_commands();
    v2d__audio_render(s_out, frames);
}

int main(void)
{
    /* ---- Wave decode (fixtures) ---- */
    reset_audio();
    {
        int size = 0;
        unsigned char *data = load_fixture("ramp8_8k_u8_mono.wav", &size);
        CHECK(data != NULL && size > 0);
        Wave w = LoadWaveFromMemory(".wav", data, size);
        CHECK(IsWaveValid(w));
        CHECK(w.frameCount == 8 && w.sampleRate == 8000 && w.sampleSize == 16 && w.channels == 1);
        const int16_t expect8[8] = { 0, 8192, 16384, 24576, 32512, -8192, -16384, -24576 };
        for (int i = 0; i < 8; i++) CHECK(((int16_t *)w.data)[i] == expect8[i]);
        UnloadWave(w);
        free(data);

        data = load_fixture("sine440_48k_s16_stereo_0.25s.wav", &size);
        w = LoadWaveFromMemory(".wav", data, size);
        CHECK(IsWaveValid(w));
        CHECK(w.frameCount == 12000 && w.sampleRate == 48000 && w.channels == 2);
        UnloadWave(w);
        free(data);

        data = load_fixture("sine660_22050_s16_mono_0.5s.wav", &size);
        w = LoadWaveFromMemory(".WAV", data, size);
        CHECK(IsWaveValid(w));
        CHECK(w.frameCount == 11025 && w.sampleRate == 22050 && w.channels == 1);
        UnloadWave(w);
        free(data);

        data = load_fixture("sine330_44100_s16_mono_0.25s.wav", &size);
        w = LoadWaveFromMemory(".wav", data, size);
        CHECK(IsWaveValid(w));
        CHECK(w.frameCount == 11025 && w.sampleRate == 44100 && w.channels == 1);
        /* Wrong extension is rejected even for valid WAV bytes. */
        Wave bad_ext = LoadWaveFromMemory(".ogg", data, size);
        CHECK(!IsWaveValid(bad_ext));
        UnloadWave(w);
        free(data);

        data = load_fixture("short_click_48k_s16_mono.wav", &size);
        w = LoadWaveFromMemory(".wav", data, size);
        CHECK(IsWaveValid(w) && w.frameCount == 64 && w.sampleRate == 48000);
        CHECK(((int16_t *)w.data)[0] == 20000 && ((int16_t *)w.data)[1] == 0);
        UnloadWave(w);
        free(data);

        const char *bad_fixtures[] = { "bad_header.wav", "three_channel.wav", "truncated.wav" };
        for (int i = 0; i < 3; i++) {
            data = load_fixture(bad_fixtures[i], &size);
            CHECK(data != NULL);
            Wave bw = LoadWaveFromMemory(".wav", data, size);
            CHECK(!IsWaveValid(bw));
            UnloadWave(bw);
            free(data);
        }
        Wave empty = LoadWaveFromMemory(".wav", NULL, 0);
        CHECK(!IsWaveValid(empty));
        Wave null_ok = LoadWaveFromMemory(NULL, (const unsigned char *)"x", 1);
        CHECK(!IsWaveValid(null_ok));

        char path[512];
        snprintf(path, sizeof(path), "%s/audio/sine330_44100_s16_mono_0.25s.wav", V2D_FIXTURE_DIR);
        Wave fw = LoadWave(path);
        CHECK(IsWaveValid(fw) && fw.frameCount == 11025 && fw.sampleRate == 44100);
        Sound fs = LoadSound(path);
        CHECK(IsSoundValid(fs));
        CHECK(fs.frameCount == 11025 && fs.stream.sampleRate == 44100 &&
              fs.stream.sampleSize == 16 && fs.stream.channels == 1);
        UnloadSound(fs);
        UnloadWave(fw);
        Wave missing = LoadWave("/nonexistent/file.wav");
        CHECK(!IsWaveValid(missing));
    }

    /* ---- Mixer golden PCM: attack ramp, steady state, natural end ---- */
    reset_audio();
    {
        int16_t pcm[128];
        for (int i = 0; i < 128; i++) pcm[i] = 1000;
        Wave w = wave_view(pcm, 128, 48000, 1);
        Sound s = LoadSoundFromWave(w);
        CHECK(IsSoundValid(s));
        CHECK(s.frameCount == 128 && s.stream.sampleRate == 48000 && s.stream.sampleSize == 16 &&
              s.stream.channels == 1 && s.stream.processor == NULL);
        PlaySound(s);
        CHECK(IsSoundPlaying(s));
        render(64);
        const float base = 1000.0f * 0.70710678f;
        CHECK(s_out[0 * 2] == s16_round(base * (1.0f / 32.0f)));
        CHECK(s_out[0 * 2 + 1] == s16_round(base * (1.0f / 32.0f)));
        CHECK(s_out[15 * 2] == s16_round(base * (16.0f / 32.0f)));
        CHECK(s_out[31 * 2] == s16_round(base));
        CHECK(s_out[40 * 2] == 707 && s_out[40 * 2 + 1] == 707);
        CHECK(IsSoundPlaying(s)); /* 64 of 128 frames consumed */
        render(64);
        CHECK(s_out[63 * 2] == 707);
        CHECK(!IsSoundPlaying(s)); /* exact natural end */
        render(8);
        for (int i = 0; i < 8 * 2; i++) CHECK(s_out[i] == 0);

        /* Restart from frame 0: attack ramp again. */
        PlaySound(s);
        CHECK(IsSoundPlaying(s));
        render(4);
        CHECK(s_out[0 * 2] == s16_round(base * (1.0f / 32.0f)));
        UnloadSound(s);
        CHECK(!IsSoundValid(s));
        CHECK(!IsSoundPlaying(s));
    }

    /* ---- Volume, pan and clamps ---- */
    reset_audio();
    {
        int16_t pcm[128];
        for (int i = 0; i < 128; i++) pcm[i] = 1000;
        Wave w = wave_view(pcm, 128, 48000, 1);
        Sound s = LoadSoundFromWave(w);

        SetSoundVolume(s, 0.5f);
        SetSoundPan(s, -1.0f);
        PlaySound(s);
        render(40);
        CHECK(s_out[39 * 2] == 500 && s_out[39 * 2 + 1] == 0);
        StopSound(s);

        Sound s2 = LoadSoundFromWave(w);
        SetSoundVolume(s2, 0.5f);
        SetSoundPan(s2, 1.0f);
        PlaySound(s2);
        render(40);
        CHECK(s_out[39 * 2] == 0 && s_out[39 * 2 + 1] == 500);
        StopSound(s2);

        Sound s3 = LoadSoundFromWave(w);
        SetSoundVolume(s3, 5.0f); /* clamps to 1 */
        SetSoundPan(s3, -9.0f);   /* clamps to -1 */
        SetSoundPitch(s3, 0.0f);  /* ignored */
        SetSoundPitch(s3, -3.0f); /* ignored */
        PlaySound(s3);
        render(40);
        CHECK(s_out[39 * 2] == 1000 && s_out[39 * 2 + 1] == 0); /* vol 1, pan -1 */
        StopSound(s3);

        Sound s4 = LoadSoundFromWave(w);
        SetSoundVolume(s4, 0.5f);
        PlaySound(s4);
        render(40);
        CHECK(s_out[39 * 2] == 354 && s_out[39 * 2 + 1] == 354);
        StopSound(s4);

        /* Master volume. */
        Sound s5 = LoadSoundFromWave(w);
        SetMasterVolume(0.5f);
        CHECK(GetMasterVolume() == 0.5f);
        PlaySound(s5);
        render(40);
        CHECK(s_out[39 * 2] == 354 && s_out[39 * 2 + 1] == 354);
        SetMasterVolume(5.0f);
        CHECK(GetMasterVolume() == 1.0f);
        SetMasterVolume(-2.0f);
        CHECK(GetMasterVolume() == 0.0f);
        SetMasterVolume(1.0f);
        CHECK(GetMasterVolume() == 1.0f);
    }

    /* ---- Rate conversion, pitch, stereo input ---- */
    reset_audio();
    {
        int16_t pcm[512];
        for (int i = 0; i < 512; i++) pcm[i] = (int16_t)(i * 100);
        Wave w = wave_view(pcm, 512, 48000, 1);
        Sound s = LoadSoundFromWave(w);
        SetSoundPan(s, -1.0f);
        SetSoundPitch(s, 2.0f);
        PlaySound(s);
        render(64);
        CHECK(s_out[40 * 2] == 8000 && s_out[40 * 2 + 1] == 0);
        render(192); /* total 256 output frames = 512 source at pitch 2 */
        CHECK(!IsSoundPlaying(s));

        int16_t pcm2[100];
        for (int i = 0; i < 100; i++) pcm2[i] = (int16_t)(i * 1000);
        Wave w2 = wave_view(pcm2, 100, 22050, 1);
        Sound s2 = LoadSoundFromWave(w2);
        SetSoundPan(s2, -1.0f);
        PlaySound(s2);
        render(64);
        CHECK_NEAR(s_out[40 * 2], 18375, 1);
        CHECK(s_out[40 * 2 + 1] == 0);
        UnloadSound(s2);

        int16_t pcm3[32];
        for (int i = 0; i < 32; i++) pcm3[i] = 1000;
        Wave w3 = wave_view(pcm3, 32, 48000, 1);
        Sound s3 = LoadSoundFromWave(w3);
        SetSoundPitch(s3, 0.5f);
        PlaySound(s3);
        render(64); /* 32 source frames at half speed = 64 output frames */
        CHECK(!IsSoundPlaying(s3));
        CHECK(s_out[40 * 2] == 707);

        int16_t pcm4[128 * 2];
        for (int i = 0; i < 128; i++) {
            pcm4[i * 2] = 1000;
            pcm4[i * 2 + 1] = 2000;
        }
        Wave w4 = wave_view(pcm4, 128, 48000, 2);
        Sound s4 = LoadSoundFromWave(w4);
        PlaySound(s4);
        render(40);
        CHECK(s_out[39 * 2] == 707 && s_out[39 * 2 + 1] == 1414);
    }

    /* ---- Clipping and multiple voices ---- */
    reset_audio();
    {
        int16_t pos[128], neg[128];
        for (int i = 0; i < 128; i++) {
            pos[i] = 20000;
            neg[i] = -20000;
        }
        Wave wp = wave_view(pos, 128, 48000, 1);
        Sound a = LoadSoundFromWave(wp);
        Sound b = LoadSoundFromWave(wp);
        SetSoundPan(a, -1.0f);
        SetSoundPan(b, -1.0f);
        PlaySound(a);
        PlaySound(b);
        render(40);
        CHECK(s_out[39 * 2] == 32767 && s_out[39 * 2 + 1] == 0);
        V2dAudioStats clipst;
        v2d_audio_stats(&clipst);
        CHECK(clipst.clipped > 0);
        StopSound(a);
        StopSound(b);
        render(40);

        Wave wn = wave_view(neg, 128, 48000, 1);
        Sound c = LoadSoundFromWave(wn);
        Sound d = LoadSoundFromWave(wn);
        SetSoundPan(c, -1.0f);
        SetSoundPan(d, -1.0f);
        PlaySound(c);
        PlaySound(d);
        render(40);
        CHECK(s_out[39 * 2] == -32768 && s_out[39 * 2 + 1] == 0);
        StopSound(a);
        StopSound(b);
        StopSound(c);
        StopSound(d);
    }

    /* ---- Pause, resume, stop, restart ---- */
    reset_audio();
    {
        int16_t pcm[128];
        for (int i = 0; i < 128; i++) pcm[i] = 1000;
        Wave w = wave_view(pcm, 128, 48000, 1);
        Sound s = LoadSoundFromWave(w);
        PlaySound(s);
        render(40);
        CHECK(s_out[39 * 2] == 707);
        PauseSound(s);
        CHECK(!IsSoundPlaying(s));
        render(16);
        for (int i = 0; i < 16 * 2; i++) CHECK(s_out[i] == 0);
        ResumeSound(s);
        CHECK(IsSoundPlaying(s));
        render(8);
        CHECK(s_out[0 * 2] == 707); /* resumes at pos 40 */
        StopSound(s);
        CHECK(!IsSoundPlaying(s));
        render(40);
        for (int i = 32 * 2; i < 40 * 2; i++) CHECK(s_out[i] == 0);
        PlaySound(s);
        CHECK(IsSoundPlaying(s));
        render(4);
        const float base = 1000.0f * 0.70710678f;
        CHECK(s_out[0 * 2] == s16_round(base * (1.0f / 32.0f)));
        render(124);
        CHECK(!IsSoundPlaying(s)); /* 4 + 124 = 128 source frames */
    }

    /* ---- Click-free re-trigger: restarting a playing sound keeps continuity ---- */
    reset_audio();
    {
        int16_t pcm[128];
        for (int i = 0; i < 128; i++) pcm[i] = 1000;
        Wave w = wave_view(pcm, 128, 48000, 1);
        Sound s = LoadSoundFromWave(w);
        PlaySound(s);
        render(40);
        CHECK(s_out[39 * 2] == 707);
        PlaySound(s); /* active voice re-triggered at pos 40 */
        render(4);
        /* Tail (31/32 * 707) + new attack (1/32 * 707) ~= 707, not a jump to 22. */
        CHECK(s_out[0 * 2] >= 700 && s_out[0 * 2] <= 714);
        CHECK(IsSoundPlaying(s));
        UnloadSound(s);
        V2dAudioStats st;
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == 0);
    }

    /* ---- Loop (whole and range) ---- */
    reset_audio();
    {
        int16_t pcm[4] = { 1000, 2000, 3000, 4000 };
        Wave w = wave_view(pcm, 4, 48000, 1);
        Sound s = LoadSoundFromWave(w);
        v2d__audio_set_loop(s, V2D_MIX_LOOP_WHOLE, 0, 0);
        SetSoundPan(s, -1.0f);
        PlaySound(s);
        render(64);
        CHECK(IsSoundPlaying(s)); /* looping keeps playing */
        CHECK(s_out[40 * 2] == 1000 && s_out[41 * 2] == 2000 && s_out[42 * 2] == 3000 &&
              s_out[43 * 2] == 4000);
        StopSound(s);
        render(40);

        Sound s2 = LoadSoundFromWave(w);
        v2d__audio_set_loop(s2, V2D_MIX_LOOP_RANGE, 1, 3);
        SetSoundPan(s2, -1.0f);
        PlaySound(s2);
        render(64);
        CHECK(IsSoundPlaying(s2));
        /* f0=1000 f1=2000 f2=3000 then 1..2 range repeats: f40=3000, f41=2000 */
        CHECK(s_out[40 * 2] == 3000 && s_out[41 * 2] == 2000 && s_out[42 * 2] == 3000);
    }

    /* ---- Voice stealing (32 voices) ---- */
    reset_audio();
    {
        int16_t pcm[8];
        for (int i = 0; i < 8; i++) pcm[i] = 500;
        Wave w = wave_view(pcm, 8, 48000, 1);
        Sound sounds[33];
        for (int i = 0; i < 33; i++) {
            sounds[i] = LoadSoundFromWave(w);
            CHECK(IsSoundValid(sounds[i]));
        }
        for (int i = 0; i < 33; i++) PlaySound(sounds[i]);
        CHECK(!IsSoundPlaying(sounds[0]));
        CHECK(IsSoundPlaying(sounds[32]));
        V2dAudioStats st;
        v2d_audio_stats(&st);
        CHECK(st.voices_active == 32);
        CHECK(st.voices_peak == 32);
        CHECK(st.stolen >= 1);
        CHECK(st.sounds_live == 33);
        CHECK(st.mem_used == 33u * 16u); /* 8 frames * 2 bytes, 16-byte aligned */
        for (int i = 0; i < 33; i++) UnloadSound(sounds[i]);
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == 0);
        CHECK(st.mem_used == 0);
        CHECK(st.mem_peak == 33u * 16u);
    }

    /* ---- Registry: 128-slot limit, stale handles ---- */
    reset_audio();
    {
        int16_t pcm[4] = { 1, 2, 3, 4 };
        Wave w = wave_view(pcm, 4, 48000, 1);
        Sound slots[V2D_AUDIO_MAX_SOUNDS];
        CHECK(V2D_AUDIO_MAX_SOUNDS == 128);
        for (int i = 0; i < V2D_AUDIO_MAX_SOUNDS; i++) {
            slots[i] = LoadSoundFromWave(w);
            CHECK(IsSoundValid(slots[i]));
        }
        Sound extra = LoadSoundFromWave(w);
        CHECK(!IsSoundValid(extra));
        V2dAudioStats st;
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == V2D_AUDIO_MAX_SOUNDS);
        UnloadSound(slots[10]);
        CHECK(!IsSoundValid(slots[10]));
        PlaySound(slots[10]); /* stale handle: no-op */
        CHECK(!IsSoundPlaying(slots[10]));
        SetSoundVolume(slots[10], 0.5f);
        UnloadSound(slots[10]); /* double unload: no-op */
        Sound reused = LoadSoundFromWave(w);
        CHECK(IsSoundValid(reused));
        CHECK(reused.stream.buffer != slots[10].stream.buffer);
        for (int i = 0; i < V2D_AUDIO_MAX_SOUNDS; i++) {
            if (i != 10) UnloadSound(slots[i]);
        }
        UnloadSound(reused);
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == 0);
    }

    /* ---- Sound aliases: shared PCM, independent voices, refcounted unload ---- */
    reset_audio();
    {
        int16_t pcm[128];
        for (int i = 0; i < 128; i++) pcm[i] = 1000;
        Wave w = wave_view(pcm, 128, 48000, 1);
        Sound s = LoadSoundFromWave(w);
        Sound a1 = LoadSoundAlias(s);
        Sound a2 = LoadSoundAlias(s);
        CHECK(IsSoundValid(s) && IsSoundValid(a1) && IsSoundValid(a2));
        CHECK(a1.frameCount == 128 && a2.stream.sampleRate == 48000 &&
              a2.stream.sampleSize == 16 && a2.stream.channels == 1);
        CHECK(a1.stream.buffer != s.stream.buffer && a1.stream.buffer != a2.stream.buffer);
        V2dAudioStats st;
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == 3);
        CHECK(st.mem_used == 128u * 2u); /* one shared PCM copy (256 bytes) */

        /* Two aliases play concurrently: independent voices mix (2 * 707 = 1414). */
        PlaySound(a1);
        PlaySound(a2);
        render(40);
        v2d_audio_stats(&st);
        CHECK(st.voices_active == 2);
        CHECK(s_out[39 * 2] == 1414 && s_out[39 * 2 + 1] == 1414);
        CHECK(IsSoundPlaying(a1) && IsSoundPlaying(a2));

        /* Per-alias volume; stopping one leaves the other playing. */
        SetSoundVolume(a1, 0.5f);
        PlaySound(a1);
        PlaySound(a2);
        render(40);
        CHECK(s_out[39 * 2] == s16_round(1000.0f * 0.70710678f * 1.5f));
        StopSound(a1);
        CHECK(!IsSoundPlaying(a1) && IsSoundPlaying(a2));

        /* Unload aliases then source; PCM freed only with the last reference. */
        UnloadSoundAlias(a1);
        CHECK(!IsSoundValid(a1));
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == 2 && st.mem_used == 256);
        UnloadSoundAlias(a2);
        CHECK(!IsSoundValid(a2));
        UnloadSound(s);
        CHECK(!IsSoundValid(s));
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == 0 && st.mem_used == 0);

        /* Source unloaded first: the alias keeps the PCM alive and still plays. */
        Sound s2 = LoadSoundFromWave(w);
        Sound a3 = LoadSoundAlias(s2);
        UnloadSound(s2);
        CHECK(!IsSoundValid(s2) && IsSoundValid(a3));
        PlaySound(a3);
        render(40);
        CHECK(s_out[39 * 2] == 707 && s_out[39 * 2 + 1] == 707);
        v2d_audio_stats(&st);
        CHECK(st.mem_used == 256);
        UnloadSoundAlias(a3);
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == 0 && st.mem_used == 0);

        /* Stale alias handle is rejected; invalid source yields an empty Sound. */
        UnloadSoundAlias(a3); /* double unload: no-op */
        PlaySound(a3);
        CHECK(!IsSoundPlaying(a3));
        Sound bad = LoadSoundAlias(a3);
        CHECK(!IsSoundValid(bad));
        Sound zero = LoadSoundAlias((Sound){ 0 });
        CHECK(!IsSoundValid(zero));

        /* Registry limit includes alias slots; aliases add no PCM allocation. */
        Sound base = LoadSoundFromWave(w);
        Sound aliases[V2D_AUDIO_MAX_SOUNDS];
        int made = 0;
        for (int i = 0; i < V2D_AUDIO_MAX_SOUNDS; i++) {
            aliases[i] = LoadSoundAlias(base);
            if (!IsSoundValid(aliases[i])) break;
            made++;
        }
        CHECK(made == V2D_AUDIO_MAX_SOUNDS - 1);
        Sound over = LoadSoundAlias(base);
        CHECK(!IsSoundValid(over));
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == V2D_AUDIO_MAX_SOUNDS);
        CHECK(st.mem_used == 256);
        for (int i = 0; i < made; i++) UnloadSoundAlias(aliases[i]);
        UnloadSound(base);
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == 0 && st.mem_used == 0);
    }

    /* ---- AudioStream push API (S13) ---- */
    reset_audio();
    {
        SetAudioStreamBufferSizeDefault(1024);
        AudioStream st = LoadAudioStream(48000, 16, 2);
        CHECK(IsAudioStreamValid(st));
        CHECK(st.processor == NULL);
        CHECK(st.sampleRate == 48000 && st.sampleSize == 16 && st.channels == 2);
        CHECK(IsAudioStreamProcessed(st));
        CHECK(!IsAudioStreamPlaying(st));
        CHECK(!IsAudioStreamValid(LoadAudioStream(48000, 8, 2)));
        CHECK(!IsAudioStreamValid(LoadAudioStream(0, 16, 2)));
        CHECK(!IsAudioStreamValid(LoadAudioStream(48000, 16, 3)));
        AudioStream zero = { 0 };
        CHECK(!IsAudioStreamValid(zero));
        CHECK(!IsAudioStreamProcessed(zero));
        CHECK(!IsAudioStreamPlaying(zero));

        static int16_t buf[1024 * 2];
        for (int i = 0; i < 1024 * 2; i++) buf[i] = 1000;
        UpdateAudioStream(st, buf, 1024);
        CHECK(IsAudioStreamProcessed(st)); /* free 3072 >= 1024 */
        UpdateAudioStream(st, buf, 1024);
        UpdateAudioStream(st, buf, 1024);
        CHECK(IsAudioStreamProcessed(st)); /* free 1024 */
        UpdateAudioStream(st, buf, 1024);  /* ring full: 4096 frames */
        CHECK(!IsAudioStreamProcessed(st));
        UpdateAudioStream(st, buf, 1024);  /* dropped, ring stays full */
        CHECK(!IsAudioStreamProcessed(st));
        render(64);
        CHECK(s_out[0] == 0); /* not playing yet; ring stays full until Play */
        CHECK(!IsAudioStreamProcessed(st));
        UnloadAudioStream(st);
        CHECK(!IsAudioStreamValid(st));

        /* Play with ramp, pause/resume continuity, volume, underrun+recovery */
        st = LoadAudioStream(48000, 16, 2);
        CHECK(IsAudioStreamValid(st));
        UpdateAudioStream(st, buf, 1024);
        PlayAudioStream(st);
        CHECK(IsAudioStreamPlaying(st));
        render(64);
        const float sbase = 1000.0f * 0.70710678f;
        CHECK(s_out[0] == s16_round(sbase * (1.0f / 32.0f)));
        CHECK(s_out[1] == s16_round(sbase * (1.0f / 32.0f)));
        CHECK(s_out[31 * 2] == s16_round(sbase));
        CHECK(s_out[40 * 2] == 707 && s_out[40 * 2 + 1] == 707);
        PauseAudioStream(st);
        CHECK(!IsAudioStreamPlaying(st));
        render(16);
        for (int i = 0; i < 16 * 2; i++) CHECK(s_out[i] == 0);
        ResumeAudioStream(st);
        CHECK(IsAudioStreamPlaying(st));
        render(16);
        CHECK(s_out[0] == 707 && s_out[1] == 707);
        SetAudioStreamVolume(st, 0.5f);
        render(32);
        CHECK(s_out[10 * 2] == s16_round(sbase * 0.5f));
        SetAudioStreamVolume(st, 1.0f);
        render(1024); /* starves: 1024 source frames consumed by now */
        V2dAudioStats ust;
        v2d_audio_stats(&ust);
        CHECK(ust.streams_live == 1);
        CHECK(ust.stream_underruns >= 1);
        uint32_t ur_before = ust.stream_underruns;
        UpdateAudioStream(st, buf, 64);
        render(32);
        CHECK(s_out[0] != 0); /* recovers after refill */
        render(24);
        v2d_audio_stats(&ust);
        CHECK(ust.stream_underruns == ur_before); /* data present: no new underrun */

        /* Stop resets positions and state; restart plays from frame 0 */
        StopAudioStream(st);
        CHECK(!IsAudioStreamPlaying(st));
        render(64);
        for (int i = 0; i < 64 * 2; i++) CHECK(s_out[i] == 0);
        CHECK(IsAudioStreamProcessed(st));
        UpdateAudioStream(st, buf, 1024);
        PlayAudioStream(st);
        CHECK(IsAudioStreamPlaying(st));
        render(8);
        CHECK(s_out[0] == s16_round(sbase * (1.0f / 32.0f)));
        UnloadAudioStream(st); /* unload while playing */
        CHECK(!IsAudioStreamValid(st));
        render(16);
        for (int i = 0; i < 16 * 2; i++) CHECK(s_out[i] == 0);
        v2d_audio_stats(&ust);
        CHECK(ust.streams_live == 0 && ust.voices_active == 0 && ust.mem_used == 0);

        /* Registry limit, ring memory, slot reuse and stale handles */
        AudioStream four[V2D_AUDIO_MAX_STREAMS];
        for (int i = 0; i < V2D_AUDIO_MAX_STREAMS; i++) {
            four[i] = LoadAudioStream(48000, 16, 2);
            CHECK(IsAudioStreamValid(four[i]));
        }
        AudioStream fifth = LoadAudioStream(48000, 16, 2);
        CHECK(!IsAudioStreamValid(fifth));
        v2d_audio_stats(&ust);
        CHECK(ust.streams_live == V2D_AUDIO_MAX_STREAMS);
        CHECK(ust.mem_used == V2D_AUDIO_MAX_STREAMS * 16384u);
        UnloadAudioStream(four[1]);
        CHECK(!IsAudioStreamValid(four[1]));
        AudioStream reuse = LoadAudioStream(48000, 16, 2);
        CHECK(IsAudioStreamValid(reuse));
        CHECK(reuse.buffer != four[1].buffer);
        for (int i = 0; i < V2D_AUDIO_MAX_STREAMS; i++) {
            if (i != 1) UnloadAudioStream(four[i]);
        }
        UnloadAudioStream(reuse);
        v2d_audio_stats(&ust);
        CHECK(ust.streams_live == 0 && ust.mem_used == 0);

        /* SetAudioStreamBufferSizeDefault affects the processed threshold */
        static int16_t big[4096 * 2];
        memset(big, 0, sizeof(big));
        SetAudioStreamBufferSizeDefault(512);
        AudioStream s512 = LoadAudioStream(48000, 16, 2);
        CHECK(IsAudioStreamValid(s512));
        UpdateAudioStream(s512, big, 512 * 7); /* 3584 frames: free 512 */
        CHECK(IsAudioStreamProcessed(s512));
        UpdateAudioStream(s512, big, 512);     /* 4096: free 0 */
        CHECK(!IsAudioStreamProcessed(s512));
        UnloadAudioStream(s512);
        SetAudioStreamBufferSizeDefault(1024);

        /* Non-48 kHz mono stream resampled in the mixer */
        AudioStream rs = LoadAudioStream(24000, 16, 1);
        CHECK(IsAudioStreamValid(rs));
        CHECK(rs.channels == 1 && rs.sampleRate == 24000);
        static int16_t mono[4096];
        for (int i = 0; i < 4096; i++) mono[i] = 1000;
        UpdateAudioStream(rs, mono, 4096);
        PlayAudioStream(rs);
        render(64); /* consumes 32 source frames (step 0.5) */
        CHECK(s_out[0] == s16_round(sbase * (1.0f / 32.0f)));
        CHECK(s_out[63 * 2] == 707);
        for (int k = 0; k < 8; k++) render(1024);
        v2d_audio_stats(&ust);
        CHECK(ust.stream_underruns >= 1);
        UnloadAudioStream(rs);
        CHECK(ust.streams_live == 0 || ust.stream_underruns >= 1);
    }

    /* ---- Allocation-free render+drain path ---- */
    reset_audio();
    {
        int16_t pcm[256];
        for (int i = 0; i < 256; i++) pcm[i] = (int16_t)(i * 10);
        Wave w = wave_view(pcm, 256, 48000, 1);
        Sound s = LoadSoundFromWave(w);
        PlaySound(s);
        s_alloc_calls = 0;
        s_alloc_counting = 1;
        v2d__audio_process_commands();
        v2d__audio_render(s_out, 64);
        s_alloc_counting = 0;
        CHECK(s_alloc_calls == 0);
        UnloadSound(s);

        AudioStream zst = LoadAudioStream(48000, 16, 2);
        CHECK(IsAudioStreamValid(zst));
        int16_t zpcm[64 * 2];
        for (int i = 0; i < 64 * 2; i++) zpcm[i] = 500;
        UpdateAudioStream(zst, zpcm, 64);
        PlayAudioStream(zst);
        s_alloc_calls = 0;
        s_alloc_counting = 1;
        v2d__audio_process_commands();
        v2d__audio_render(s_out, 32);
        s_alloc_counting = 0;
        CHECK(s_alloc_calls == 0);
        UnloadAudioStream(zst);
    }

    /* ---- Command ring: ordering, full/empty (raw API) ---- */
    reset_audio();
    {
        uint32_t op = 0, sg = 0;
        float arg = 0.0f;
        CHECK(v2d__audio_cmd_pop_raw(&op, &sg, &arg) == 0);
        for (uint32_t i = 0; i < V2D_AUDIO_CMD_QUEUE; i++) {
            CHECK(v2d__audio_cmd_push_raw(100u + i, 200u + i, (float)i) == 0u);
        }
        CHECK(v2d__audio_cmd_push_raw(999u, 999u, 0.0f) == 1u); /* full */
        for (uint32_t i = 0; i < V2D_AUDIO_CMD_QUEUE; i++) {
            CHECK(v2d__audio_cmd_pop_raw(&op, &sg, &arg) == 1);
            CHECK(op == 100u + i && sg == 200u + i && arg == (float)i);
        }
        CHECK(v2d__audio_cmd_pop_raw(&op, &sg, &arg) == 0);
    }

    /* ---- OOM and stats zeroing ---- */
    v2d__audio_core_shutdown();
    {
        V2dAudioStats st;
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == 0 && st.buffers == 0 && st.mem_used == 0);
        CHECK(v2d__audio_core_attach(s_small_block, sizeof(s_small_block)) == 0);
        int16_t pcm[100];
        for (int i = 0; i < 100; i++) pcm[i] = 1;
        Wave w = wave_view(pcm, 100, 48000, 1);
        Sound s = LoadSoundFromWave(w);
        CHECK(!IsSoundValid(s)); /* 200 bytes > 64-byte block */
        v2d_audio_stats(&st);
        CHECK(st.mem_used == 0);
        CHECK(!IsSoundValid((Sound){ 0 }));
        Sound bad_handle = { 0 };
        bad_handle.stream.buffer = (rAudioBuffer *)(uintptr_t)0x00010001u;
        CHECK(!IsSoundValid(bad_handle));
    }

    /* ---- Stats and recorded mix/error counters ---- */
    reset_audio();
    {
        int16_t pcm[64];
        for (int i = 0; i < 64; i++) pcm[i] = 100;
        Wave w = wave_view(pcm, 64, 48000, 1);
        Sound s = LoadSoundFromWave(w);
        PlaySound(s);
        render(64);
        V2dAudioStats st;
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == 1 && st.sounds_loaded_total == 1);
        CHECK(st.buffers >= 1 && st.frames >= 64);
        CHECK(st.voices_active == 0); /* 64-frame sound finished */
        v2d__audio_record_mix(500);
        v2d__audio_record_mix(12000); /* > 10.67 ms -> xrun */
        v2d__audio_record_output_error();
        v2d__audio_record_reopen();
        v2d_audio_stats(&st);
        CHECK(st.mix_us_max == 12000);
        CHECK(st.mix_us_avg == (500u + 12000u) / 2u);
        CHECK(st.xruns == 1);
        CHECK(st.output_errors == 1 && st.reopens == 1);
        UnloadSound(s);
        v2d_audio_stats(&st);
        CHECK(st.sounds_live == 0 && st.sounds_freed_total == 1);
        CHECK(st.mem_used == 0 && st.mem_peak == 128);
        v2d_audio_stats(NULL); /* safe */
    }

    v2d__audio_core_shutdown();

    if (s_failures) {
        fprintf(stderr, "test_audio: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_audio: ok\n");
    return 0;
}
