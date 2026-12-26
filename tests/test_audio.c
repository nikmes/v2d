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

bool SaveFileData(const char *fileName, const void *data, int dataSize)
{
    if (!fileName || !data || dataSize < 0) return false;
    FILE *f = fopen(fileName, "wb");
    if (!f) return false;
    size_t wrote = fwrite(data, 1, (size_t)dataSize, f);
    fclose(f);
    return wrote == (size_t)dataSize;
}

bool SaveFileText(const char *fileName, const char *text)
{
    if (!fileName || !text) return false;
    FILE *f = fopen(fileName, "wb");
    if (!f) return false;
    size_t len = strlen(text);
    size_t wrote = fwrite(text, 1, len, f);
    fclose(f);
    return wrote == len;
}

const char *GetFileNameWithoutExt(const char *filePath)
{
    static char name[256];
    if (!filePath) return NULL;
    const char *base = strrchr(filePath, '/');
    base = base ? base + 1 : filePath;
    snprintf(name, sizeof(name), "%s", base);
    char *dot = strrchr(name, '.');
    if (dot) *dot = '\0';
    return name;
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

/* ---- S15 callback / processor helpers ---- */
static int s_cb_calls;
static int s_cb_frames;
static unsigned s_cb_phase;
static int s_proc_calls;
static int s_noop_calls;
static char s_order[64];
static int s_order_n;

static void cb_sine_f32_mono(void *buffer, unsigned int frames)
{
    float *out = (float *)buffer;
    s_cb_calls++;
    s_cb_frames += (int)frames;
    for (unsigned int i = 0; i < frames; i++) {
        out[i] = sinf(2.0f * 3.14159265358979f * 440.0f * (float)s_cb_phase / 48000.0f);
        s_cb_phase++;
    }
}

static void cb_const_s16_mono(void *buffer, unsigned int frames)
{
    int16_t *out = (int16_t *)buffer;
    s_cb_calls++;
    s_cb_frames += (int)frames;
    for (unsigned int i = 0; i < frames; i++) out[i] = 1000;
}

static void cb_const_s16_mono_2000(void *buffer, unsigned int frames)
{
    int16_t *out = (int16_t *)buffer;
    s_cb_calls++;
    s_cb_frames += (int)frames;
    for (unsigned int i = 0; i < frames; i++) out[i] = 2000;
}

static void cb_const_s16_stereo(void *buffer, unsigned int frames)
{
    int16_t *out = (int16_t *)buffer;
    s_cb_calls++;
    s_cb_frames += (int)frames;
    for (unsigned int i = 0; i < frames; i++) {
        out[i * 2] = 1000;
        out[i * 2 + 1] = 2000;
    }
}

static void cb_const_u8_mono(void *buffer, unsigned int frames)
{
    uint8_t *out = (uint8_t *)buffer;
    s_cb_calls++;
    s_cb_frames += (int)frames;
    for (unsigned int i = 0; i < frames; i++) out[i] = 192;
}

static void proc_half(void *buffer, unsigned int frames)
{
    float *out = (float *)buffer;
    for (unsigned int i = 0; i < frames * 2u; i++) out[i] *= 0.5f;
    s_proc_calls++;
}

static void proc_zero(void *buffer, unsigned int frames)
{
    float *out = (float *)buffer;
    memset(out, 0, (size_t)frames * 2u * sizeof(float));
    s_proc_calls++;
}

static void proc_noop(void *buffer, unsigned int frames)
{
    (void)buffer;
    (void)frames;
    s_noop_calls++;
}

static void proc_record_a(void *buffer, unsigned int frames)
{
    float *out = (float *)buffer;
    if (s_order_n < (int)sizeof(s_order)) s_order[s_order_n++] = 'A';
    for (unsigned int i = 0; i < frames * 2u; i++) out[i] *= 0.5f;
    s_proc_calls++;
}

static void proc_record_b(void *buffer, unsigned int frames)
{
    float *out = (float *)buffer;
    if (s_order_n < (int)sizeof(s_order)) s_order[s_order_n++] = 'B';
    for (unsigned int i = 0; i < frames * 2u; i++) out[i] *= 2.0f;
    s_proc_calls++;
}

static void proc_mixed_half(void *buffer, unsigned int frames)
{
    float *out = (float *)buffer;
    for (unsigned int i = 0; i < frames * 2u; i++) out[i] *= 0.5f;
    s_proc_calls++;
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
        AudioStream s8 = LoadAudioStream(48000, 8, 2);
        CHECK(IsAudioStreamValid(s8));
        CHECK(s8.sampleSize == 8 && s8.channels == 2);
        UnloadAudioStream(s8);
        CHECK(!IsAudioStreamValid(LoadAudioStream(48000, 24, 2)));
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


    /* ---- S15-T0: wave copy/crop/format/samples/export/code ---- */
    reset_audio();
    {
        uint8_t u8[4] = { 128, 192, 64, 255 };
        Wave w8;
        memset(&w8, 0, sizeof(w8));
        w8.frameCount = 4;
        w8.sampleRate = 8000;
        w8.sampleSize = 8;
        w8.channels = 1;
        w8.data = u8;
        float *smp = LoadWaveSamples(w8);
        CHECK(smp != NULL);
        CHECK_NEAR(smp[0], 0.0f, 1e-6f);
        CHECK_NEAR(smp[1], 0.5f, 1e-6f);
        CHECK_NEAR(smp[2], -0.5f, 1e-6f);
        CHECK_NEAR(smp[3], 127.0f / 128.0f, 1e-6f);
        UnloadWaveSamples(smp);
        UnloadWaveSamples(NULL);

        Wave f = WaveCopy(w8);
        CHECK(f.data != NULL && f.data != (void *)u8 && f.frameCount == 4 && f.sampleSize == 8);
        CHECK(((uint8_t *)f.data)[1] == 192);
        WaveFormat(&f, 16000, 16, 2);
        CHECK(f.frameCount == 8 && f.sampleRate == 16000 && f.sampleSize == 16 &&
              f.channels == 2);
        int16_t *f16 = (int16_t *)f.data;
        CHECK(f16[0] == 0 && f16[1] == 0);
        CHECK(f16[2] == 8191 && f16[3] == 8191);
        CHECK(f16[4] == 16383 && f16[5] == 16383);
        UnloadWave(f);

        int16_t pcm[6] = { 100, 200, 300, 400, 500, 600 };
        Wave w = wave_view(pcm, 6, 48000, 1);
        Wave c = WaveCopy(w);
        CHECK(c.data != NULL && c.data != (void *)pcm && c.frameCount == 6 &&
              c.sampleRate == 48000 && c.sampleSize == 16 && c.channels == 1);
        CHECK(memcmp(c.data, pcm, sizeof(pcm)) == 0);
        WaveCrop(&c, 1, 5);
        CHECK(c.frameCount == 4);
        CHECK(((int16_t *)c.data)[0] == 200 && ((int16_t *)c.data)[3] == 500);
        WaveCrop(&c, 4, 4);
        CHECK(c.frameCount == 4);
        WaveCrop(&c, 0, 5);
        CHECK(c.frameCount == 4);
        WaveCrop(&c, 2, 2);
        CHECK(c.frameCount == 4);
        UnloadWave(c);

        int16_t st4[8] = { 1000, -1000, 2000, -2000, 3000, -3000, 4000, -4000 };
        Wave ws;
        memset(&ws, 0, sizeof(ws));
        ws.frameCount = 4;
        ws.sampleRate = 48000;
        ws.sampleSize = 16;
        ws.channels = 2;
        ws.data = st4;
        Wave ms = WaveCopy(ws);
        WaveFormat(&ms, 48000, 16, 1);
        CHECK(ms.frameCount == 4 && ms.channels == 1 && ms.sampleSize == 16);
        int16_t *mp = (int16_t *)ms.data;
        CHECK(mp[0] == 999 && mp[1] == 1999 && mp[2] == 2999 && mp[3] == 3999);
        /* 16-bit -> 32-bit float: normalized by 32768 (raylib reference). */
        WaveFormat(&ms, 48000, 32, 1);
        CHECK(ms.frameCount == 4 && ms.sampleSize == 32);
        float *mf = (float *)ms.data;
        CHECK_NEAR(mf[0], 999.0f / 32768.0f, 1e-6f);
        CHECK_NEAR(mf[1], 1999.0f / 32768.0f, 1e-6f);
        UnloadWave(ms);

        /* Float rate conversion 48k -> 24k and 48k -> 96k, mono -> stereo. */
        float fsrc[4] = { 0.25f, 0.5f, 0.75f, 1.0f };
        Wave fw;
        memset(&fw, 0, sizeof(fw));
        fw.frameCount = 4;
        fw.sampleRate = 48000;
        fw.sampleSize = 32;
        fw.channels = 1;
        fw.data = fsrc;
        Wave fd = WaveCopy(fw);
        WaveFormat(&fd, 24000, 32, 1);
        CHECK(fd.frameCount == 2 && fd.sampleRate == 24000);
        mf = (float *)fd.data;
        CHECK_NEAR(mf[0], 0.25f, 1e-6f);
        CHECK_NEAR(mf[1], 0.75f, 1e-6f);
        WaveFormat(&fd, 48000, 32, 2);
        CHECK(fd.frameCount == 4 && fd.channels == 2);
        mf = (float *)fd.data;
        CHECK_NEAR(mf[0], 0.25f, 1e-6f);
        CHECK_NEAR(mf[1], 0.25f, 1e-6f);
        CHECK_NEAR(mf[6], 0.75f, 1e-6f);
        CHECK_NEAR(mf[7], 0.75f, 1e-6f);
        UnloadWave(fd);
        Wave fu = WaveCopy(fw);
        WaveFormat(&fu, 96000, 32, 1);
        CHECK(fu.frameCount == 8 && fu.sampleRate == 96000);
        mf = (float *)fu.data;
        CHECK_NEAR(mf[0], 0.25f, 1e-6f);
        CHECK_NEAR(mf[1], 0.375f, 1e-6f);
        CHECK_NEAR(mf[2], 0.5f, 1e-6f);
        CHECK_NEAR(mf[7], 1.0f, 1e-6f);
        UnloadWave(fu);

        int16_t ref16[4] = { 0, 16384, -16384, 32767 };
        Wave wr = wave_view(ref16, 4, 44100, 1);
        float *rs = LoadWaveSamples(wr);
        CHECK(rs != NULL);
        CHECK_NEAR(rs[0], 0.0f, 1e-6f);
        CHECK_NEAR(rs[1], 0.5f, 1e-6f);
        CHECK_NEAR(rs[2], -0.5f, 1e-6f);
        CHECK_NEAR(rs[3], 32767.0f / 32768.0f, 1e-6f);
        UnloadWaveSamples(rs);
        CHECK(LoadWaveSamples((Wave){ 0 }) == NULL);

        /* Export 16-bit stereo WAV and parse it back. */
        const char *wavPath = "/tmp/v2d_s15_export.wav";
        Wave we = WaveCopy(ws);
        CHECK(ExportWave(we, wavPath));
        Wave back = LoadWave(wavPath);
        CHECK(IsWaveValid(back));
        CHECK(back.frameCount == 4 && back.sampleRate == 48000 && back.sampleSize == 16 &&
              back.channels == 2);
        CHECK(memcmp(back.data, st4, sizeof(st4)) == 0);
        UnloadWave(back);
        UnloadWave(we);
        remove(wavPath);

        /* Export 32-bit float WAV: IEEE float tag 3, float payload. */
        const char *wavF32 = "/tmp/v2d_s15_export_f32.wav";
        const char *rawPath = "/tmp/v2d_s15_export.raw";
        float fdata[2] = { 0.25f, -0.5f };
        Wave wf;
        memset(&wf, 0, sizeof(wf));
        wf.frameCount = 2;
        wf.sampleRate = 48000;
        wf.sampleSize = 32;
        wf.channels = 1;
        wf.data = fdata;
        CHECK(ExportWave(wf, wavF32));
        int fsz = 0;
        unsigned char *fwav = LoadFileData(wavF32, &fsz);
        CHECK(fwav != NULL && fsz >= 52);
        if (fwav) {
            CHECK(memcmp(fwav, "RIFF", 4) == 0 && memcmp(fwav + 8, "WAVE", 4) == 0);
            CHECK(fwav[20] == 3 && fwav[21] == 0);
            CHECK(fwav[22] == 1 && fwav[34] == 32);
            CHECK(memcmp(fwav + 44, fdata, sizeof(fdata)) == 0);
            UnloadFileData(fwav);
        }
        remove(wavF32);
        CHECK(ExportWave(wf, rawPath));
        unsigned char *raw = LoadFileData(rawPath, &fsz);
        CHECK(raw != NULL && fsz == (int)sizeof(fdata));
        if (raw) {
            CHECK(memcmp(raw, fdata, sizeof(fdata)) == 0);
            UnloadFileData(raw);
        }
        remove(rawPath);
        CHECK(!ExportWave(wf, "/tmp/v2d_s15_export.xyz"));

        /* ExportWaveAsCode: float branch and byte branch. */
        const char *codeH = "/tmp/v2d_s15_code.h";
        CHECK(ExportWaveAsCode(wf, codeH));
        unsigned char *txt = LoadFileData(codeH, &fsz);
        CHECK(txt != NULL && fsz > 0);
        if (txt) {
            char *one = (char *)__real_malloc((size_t)fsz + 1u);
            memcpy(one, txt, (size_t)fsz);
            one[fsz] = '\0';
            CHECK(strstr(one, "WaveAsCode exporter v1.1") != NULL);
            CHECK(strstr(one, "#define V2D_S15_CODE_FRAME_COUNT      2") != NULL);
            CHECK(strstr(one, "#define V2D_S15_CODE_SAMPLE_RATE      48000") != NULL);
            CHECK(strstr(one, "#define V2D_S15_CODE_SAMPLE_SIZE      32") != NULL);
            CHECK(strstr(one, "#define V2D_S15_CODE_CHANNELS         1") != NULL);
            CHECK(strstr(one, "static float V2D_S15_CODE_DATA[2]") != NULL);
            CHECK(strstr(one, "0.2500f") != NULL && strstr(one, "-0.5000f") != NULL);
            __real_free(one);
            UnloadFileData(txt);
        }
        remove(codeH);
        const char *code16 = "/tmp/v2d_s15_w16.h";
        int16_t w16d[2] = { 0x1234, -2 };
        Wave w16;
        memset(&w16, 0, sizeof(w16));
        w16.frameCount = 2;
        w16.sampleRate = 22050;
        w16.sampleSize = 16;
        w16.channels = 1;
        w16.data = w16d;
        CHECK(ExportWaveAsCode(w16, code16));
        txt = LoadFileData(code16, &fsz);
        CHECK(txt != NULL && fsz > 0);
        if (txt) {
            char *one = (char *)__real_malloc((size_t)fsz + 1u);
            memcpy(one, txt, (size_t)fsz);
            one[fsz] = '\0';
            CHECK(strstr(one, "static unsigned char V2D_S15_W16_DATA[4]") != NULL);
            CHECK(strstr(one, "0x34, 0x12, 0xfe, 0xff") != NULL);
            __real_free(one);
            UnloadFileData(txt);
        }
        remove(code16);
    }

    /* ---- S15-T1: UpdateSound + SetAudioPoolSize ---- */
    reset_audio();
    {
        V2dAudioStats st0, st1;
        v2d_audio_stats(&st0);
        SetAudioPoolSize(1024 * 1024);
        SetAudioPoolSize(0);
        v2d_audio_stats(&st1);
        CHECK(st0.mem_used == st1.mem_used && st0.mem_peak == st1.mem_peak);

        int16_t pcm[128];
        for (int i = 0; i < 128; i++) pcm[i] = 1000;
        Wave w = wave_view(pcm, 128, 48000, 1);
        Sound snd = LoadSoundFromWave(w);
        Sound alias = LoadSoundAlias(snd);
        PlaySound(snd);
        render(40);
        CHECK(s_out[39 * 2] == 707);
        v2d_audio_stats(&st0);
        CHECK(st0.voices_active == 1);

        int16_t upd[128];
        for (int i = 0; i < 128; i++) upd[i] = 2000;
        UpdateSound(snd, upd, 128);
        CHECK(!IsSoundPlaying(snd));
        v2d_audio_stats(&st1);
        CHECK(st1.voices_active == 0);
        PlaySound(alias);
        render(40);
        CHECK(s_out[39 * 2] == 1414);
        StopSound(alias);
        render(40);

        int16_t big[256];
        for (int i = 0; i < 256; i++) big[i] = 3000;
        UpdateSound(snd, big, 999); /* clamps to 128 frames */
        PlaySound(snd);
        render(40);
        CHECK(s_out[39 * 2] == s16_round(3000.0f * 0.70710678f));
        StopSound(snd);
        render(16);

        Sound bad;
        memset(&bad, 0, sizeof(bad));
        bad.stream.buffer = (rAudioBuffer *)(uintptr_t)0x00010001u;
        UpdateSound(bad, big, 1);
        UpdateSound(snd, NULL, 1);
        UpdateSound(snd, big, 0);
        UnloadSoundAlias(alias);
        UnloadSound(snd);
    }

    /* ---- S15-T2: stream formats, callbacks, processors ---- */
    reset_audio();
    {
        s_cb_calls = 0;
        s_cb_frames = 0;
        s_cb_phase = 0;
        AudioStream st = LoadAudioStream(48000, 32, 1);
        CHECK(IsAudioStreamValid(st));
        CHECK(st.sampleSize == 32 && st.channels == 1);
        SetAudioStreamCallback(st, cb_sine_f32_mono);
        CHECK(!IsAudioStreamProcessed(st));
        float dummy[16];
        memset(dummy, 0, sizeof(dummy));
        UpdateAudioStream(st, dummy, 16); /* ignored while callback set */
        PlayAudioStream(st);
        render(64);
        CHECK(s_cb_calls == 1 && s_cb_frames == 64);
        float exp63 = sinf(2.0f * 3.14159265358979f * 440.0f * 63.0f / 48000.0f);
        CHECK_NEAR(s_out[63 * 2], s16_round(exp63 * 32767.0f * 0.70710678f), 4);
        CHECK(s_out[63 * 2] == s_out[63 * 2 + 1]);
        render(64);
        CHECK(s_cb_calls == 2 && s_cb_frames == 128);
        float exp127 = sinf(2.0f * 3.14159265358979f * 440.0f * 127.0f / 48000.0f);
        CHECK_NEAR(s_out[63 * 2], s16_round(exp127 * 32767.0f * 0.70710678f), 4);
        V2dAudioStats cbst;
        v2d_audio_stats(&cbst);
        CHECK(cbst.stream_underruns == 0);
        StopAudioStream(st);
        render(16);
        CHECK(s_cb_calls == 2);
        SetAudioStreamCallback(st, NULL);
        CHECK(IsAudioStreamProcessed(st));
        float *fpush = (float *)__real_malloc(1024u * sizeof(float));
        for (int i = 0; i < 1024; i++) fpush[i] = 0.5f;
        UpdateAudioStream(st, fpush, 1024);
        UpdateAudioStream(st, fpush, 1024);
        UpdateAudioStream(st, fpush, 1024);
        CHECK(IsAudioStreamProcessed(st)); /* 3072/4096 used: 1024 free */
        UpdateAudioStream(st, fpush, 1024); /* ring full */
        CHECK(!IsAudioStreamProcessed(st));
        PlayAudioStream(st);
        render(40);
        CHECK(s_out[39 * 2] == s16_round(0.5f * 32767.0f * 0.70710678f));
        UnloadAudioStream(st);
        __real_free(fpush);

        /* 8-bit callback stream (U8 -> float conversion) */
        reset_audio();
        s_cb_calls = 0;
        AudioStream u8st = LoadAudioStream(48000, 8, 1);
        CHECK(IsAudioStreamValid(u8st));
        SetAudioStreamCallback(u8st, cb_const_u8_mono);
        PlayAudioStream(u8st);
        render(40);
        CHECK(s_cb_calls == 1);
        CHECK(s_out[39 * 2] == 11585);
        UnloadAudioStream(u8st);

        /* 16-bit stereo callback fast path */
        reset_audio();
        s_cb_calls = 0;
        AudioStream s16st = LoadAudioStream(48000, 16, 2);
        SetAudioStreamCallback(s16st, cb_const_s16_stereo);
        PlayAudioStream(s16st);
        render(40);
        CHECK(s_cb_calls == 1);
        CHECK(s_out[39 * 2] == 707 && s_out[39 * 2 + 1] == 1414);
        UnloadAudioStream(s16st);

        /* Switching callback while playing keeps ring/voice position (no reset). */
        reset_audio();
        s_cb_calls = 0;
        st = LoadAudioStream(48000, 16, 1);
        SetAudioStreamCallback(st, cb_const_s16_mono);
        PlayAudioStream(st);
        render(64);
        CHECK(s_out[63 * 2] == 707);
        SetAudioStreamCallback(st, cb_const_s16_mono_2000);
        render(64);
        CHECK(s_cb_calls == 2);
        CHECK(s_out[0] == 1414 && s_out[63 * 2] == 1414);
        UnloadAudioStream(st);

        /* Source processors: order, gain, detach, duplicates, limits. */
        reset_audio();
        s_proc_calls = 0;
        s_order_n = 0;
        st = LoadAudioStream(48000, 16, 1);
        int16_t pcm[1024];
        for (int i = 0; i < 1024; i++) pcm[i] = 1000;
        UpdateAudioStream(st, pcm, 1024);
        PlayAudioStream(st);
        AttachAudioStreamProcessor(st, proc_record_a);
        AttachAudioStreamProcessor(st, proc_record_b);
        render(40);
        CHECK(s_proc_calls == 2 && s_order_n == 2);
        CHECK(s_order[0] == 'A' && s_order[1] == 'B');
        CHECK(s_out[39 * 2] == 707);
        DetachAudioStreamProcessor(st, proc_record_b);
        render(40);
        CHECK(s_out[39 * 2] == 354);
        DetachAudioStreamProcessor(st, proc_record_a);
        render(40);
        CHECK(s_out[39 * 2] == 707);
        UnloadAudioStream(st);

        reset_audio();
        st = LoadAudioStream(48000, 16, 1);
        UpdateAudioStream(st, pcm, 1024);
        PlayAudioStream(st);
        s_noop_calls = 0;
        for (int i = 0; i < V2D_MIX_MAX_PROCESSORS + 1; i++)
            AttachAudioStreamProcessor(st, proc_noop);
        render(16);
        CHECK(s_noop_calls == V2D_MIX_MAX_PROCESSORS);
        DetachAudioStreamProcessor(st, proc_noop);
        render(16);
        CHECK(s_noop_calls == V2D_MIX_MAX_PROCESSORS);
        UnloadAudioStream(st);

        /* Mixed processor on stream + sound, then detach. */
        reset_audio();
        int16_t spcm[128];
        for (int i = 0; i < 128; i++) spcm[i] = 1000;
        Sound snd = LoadSoundFromWave(wave_view(spcm, 128, 48000, 1));
        AudioStream st2 = LoadAudioStream(48000, 16, 2);
        int16_t pcm2[1024 * 2];
        for (int i = 0; i < 1024 * 2; i++) pcm2[i] = 1000;
        UpdateAudioStream(st2, pcm2, 1024);
        PlayAudioStream(st2);
        render(40);
        CHECK(s_out[39 * 2] == 707 && s_out[39 * 2 + 1] == 707);
        AttachAudioMixedProcessor(proc_mixed_half);
        render(40);
        CHECK(s_out[39 * 2] == 354 && s_out[39 * 2 + 1] == 354);
        DetachAudioMixedProcessor(proc_mixed_half);
        render(40);
        CHECK(s_out[39 * 2] == 707 && s_out[39 * 2 + 1] == 707);
        UnloadAudioStream(st2);

        reset_audio();
        snd = LoadSoundFromWave(wave_view(spcm, 128, 48000, 1));
        st2 = LoadAudioStream(48000, 16, 2);
        UpdateAudioStream(st2, pcm2, 1024);
        PlayAudioStream(st2);
        PlaySound(snd);
        AttachAudioMixedProcessor(proc_zero);
        render(40);
        for (int i = 0; i < 80; i++) CHECK(s_out[i] == 0);
        DetachAudioMixedProcessor(proc_zero);
        render(40);
        int nz = 0;
        for (int i = 0; i < 80; i++) nz += (s_out[i] != 0);
        CHECK(nz > 0);
        UnloadAudioStream(st2);
        UnloadSound(snd);

        /* Sound.stream processor support. */
        reset_audio();
        snd = LoadSoundFromWave(wave_view(spcm, 128, 48000, 1));
        PlaySound(snd);
        AttachAudioStreamProcessor(snd.stream, proc_half);
        render(40);
        CHECK(s_out[39 * 2] == 354);
        DetachAudioStreamProcessor(snd.stream, proc_half);
        render(40);
        CHECK(s_out[39 * 2] == 707);
        UnloadSound(snd);

        /* music.stream processor via fixture WAV. */
        reset_audio();
        int fsize = 0;
        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/music/tone48k_s16_mono.wav", V2D_FIXTURE_DIR);
        unsigned char *fdata = LoadFileData(fpath, &fsize);
        CHECK(fdata != NULL);
        Music mus = LoadMusicStreamFromMemory(".wav", fdata, fsize);
        __real_free(fdata);
        CHECK(IsMusicValid(mus));
        PlayMusicStream(mus);
        render(1);
        v2d__audio_music_service();
        s_proc_calls = 0;
        AttachAudioStreamProcessor(mus.stream, proc_zero);
        render(64);
        CHECK(s_proc_calls > 0);
        for (int i = 0; i < 128; i++) CHECK(s_out[i] == 0);
        DetachAudioStreamProcessor(mus.stream, proc_zero);
        v2d__audio_music_service();
        render(64);
        int mnz = 0;
        for (int i = 0; i < 128; i++) mnz += (s_out[i] != 0);
        CHECK(mnz > 0);
        UnloadMusicStream(mus);

        /* Processor chain is cleared when its source slot is unloaded/reused. */
        reset_audio();
        s_proc_calls = 0;
        st = LoadAudioStream(48000, 16, 1);
        UpdateAudioStream(st, pcm, 1024);
        PlayAudioStream(st);
        AttachAudioStreamProcessor(st, proc_half);
        render(40);
        CHECK(s_out[39 * 2] == 354);
        UnloadAudioStream(st);
        AudioStream reused = LoadAudioStream(48000, 16, 1);
        CHECK(IsAudioStreamValid(reused));
        UpdateAudioStream(reused, pcm, 1024);
        PlayAudioStream(reused);
        render(40);
        CHECK(s_out[39 * 2] == 707);
        UnloadAudioStream(reused);

        /* Zero-allocation render with callback + processor active. */
        reset_audio();
        s_cb_calls = 0;
        AudioStream zc = LoadAudioStream(48000, 16, 1);
        SetAudioStreamCallback(zc, cb_const_s16_mono);
        AttachAudioStreamProcessor(zc, proc_half);
        PlayAudioStream(zc);
        s_alloc_calls = 0;
        s_alloc_counting = 1;
        v2d__audio_process_commands();
        v2d__audio_render(s_out, 64);
        s_alloc_counting = 0;
        CHECK(s_alloc_calls == 0);
        CHECK(s_out[39 * 2] == 354);
        UnloadAudioStream(zc);
    }

    v2d__audio_core_shutdown();

    if (s_failures) {
        fprintf(stderr, "test_audio: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_audio: ok\n");
    return 0;
}
