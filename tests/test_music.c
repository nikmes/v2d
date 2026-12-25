#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "v2d.h"
#include "v2d_audio.h"
#include "v2d_decoder.h"
#include "v2d_music.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

#define CHECK_NEAR(a, b, tol) CHECK(fabsf((float)(a) - (float)(b)) <= (tol))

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

const V2dAudioPlatformOps *v2d__platform_audio_ops(void)
{
    return NULL;
}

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

static unsigned char s_block[4 * 1024 * 1024];
static int16_t s_out[2048 * 2];

static void reset_audio(void)
{
    v2d__audio_core_attach(s_block, sizeof(s_block));
}

static unsigned char *read_fixture(const char *dir, const char *name, int *size_out)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s/%s", V2D_FIXTURE_DIR, dir, name);
    return LoadFileData(path, size_out);
}

static const char *ext_of(const char *name)
{
    return strrchr(name, '.');
}

static uint32_t fnv_s16(const int16_t *pcm, size_t samples)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < samples; i++) {
        uint8_t b0 = (uint8_t)((uint16_t)pcm[i] & 0xFFu);
        uint8_t b1 = (uint8_t)(((uint16_t)pcm[i] >> 8) & 0xFFu);
        h ^= b0;
        h *= 16777619u;
        h ^= b1;
        h *= 16777619u;
    }
    return h;
}

static void render(int16_t *out, int frames)
{
    memset(out, 0, (size_t)frames * 2u * sizeof(int16_t));
    v2d__audio_process_commands();
    v2d__audio_render(out, frames);
}

static void render_discard(int frames)
{
    static int16_t tmp[2048 * 2];
    render(tmp, frames);
}

/* Start playback in inline host mode: Play, let the mixer ack the rewind epoch, then fill. */
static void music_start(Music m)
{
    PlayMusicStream(m);
    render_discard(1);
    v2d__audio_music_service();
}

static int load_ref_wav(const char *name, int16_t **pcm_out, uint32_t *frames_out,
                        unsigned *ch_out)
{
    int size = 0;
    unsigned char *data = read_fixture("music", name, &size);
    if (!data) return -1;
    V2dDecoder d;
    if (v2d__decoder_open(&d, ext_of(name), data, size) < 0) {
        free(data);
        return -1;
    }
    size_t count = (size_t)d.total_frames * d.channels;
    int16_t *pcm = (int16_t *)__real_malloc(count * sizeof(int16_t));
    if (!pcm) {
        v2d__decoder_close(&d);
        free(data);
        return -1;
    }
    size_t done = 0;
    while (done < count) {
        int n = v2d__decoder_read(&d, pcm + done, (int)(count - done));
        if (n <= 0) break;
        done += (size_t)n * d.channels;
    }
    *pcm_out = pcm;
    *frames_out = (uint32_t)(done / d.channels);
    *ch_out = d.channels;
    v2d__decoder_close(&d);
    free(data);
    return 0;
}

int main(void)
{
    /* ---- S09-T1: decoders on fixtures (frame counts, FNV checksums, seek tails) ---- */
    {
        struct {
            const char *name;
            uint32_t frames;
            uint32_t rate;
            uint32_t channels;
            uint32_t fnv;
        } fixtures[] = {
            { "tone48k_s16_mono.wav", 24000, 48000, 1, 0x8C07D125u },
            { "tone48k_s16_mono.ogg", 24000, 48000, 1, 0xC2867A75u },
            { "tone48k_s16_mono.mp3", 24000, 48000, 1, 0x2BD0E548u },
            { "tone48k_s16_mono.qoa", 24000, 48000, 1, 0x2716B2CAu },
            { "tone44k_s16_stereo.wav", 22050, 44100, 2, 0x289A4495u },
            { "tone44k_s16_stereo.ogg", 22050, 44100, 2, 0xDB4EE1A1u },
            { "tone44k_s16_stereo.mp3", 22050, 44100, 2, 0xEA5FDC7Du },
            { "tone22k_s16_mono.wav", 11025, 22050, 1, 0x84D74086u },
            { "tone22k_s16_mono.qoa", 11025, 22050, 1, 0x9D849F52u },
        };
        for (unsigned i = 0; i < sizeof(fixtures) / sizeof(fixtures[0]); i++) {
            int size = 0;
            unsigned char *data = read_fixture("music", fixtures[i].name, &size);
            CHECK(data != NULL && size > 0);
            V2dDecoder d;
            CHECK(v2d__decoder_open(&d, ext_of(fixtures[i].name), data, size) == 0);
            CHECK(d.total_frames == fixtures[i].frames);
            CHECK(d.rate == fixtures[i].rate);
            CHECK(d.channels == fixtures[i].channels);
            size_t count = (size_t)d.total_frames * d.channels;
            int16_t *pcm = (int16_t *)__real_malloc(count * sizeof(int16_t));
            CHECK(pcm != NULL);
            size_t done = 0;
            while (done < count) {
                int n = v2d__decoder_read(&d, pcm + done, 1024);
                if (n < 0) {
                    CHECK(0);
                    break;
                }
                if (n == 0) break;
                done += (size_t)n * d.channels;
            }
            CHECK(done == count);
            CHECK(fnv_s16(pcm, count) == fixtures[i].fnv);
            CHECK(v2d__decoder_read(&d, pcm, 64) == 0);

            /* Seek to the middle and compare the tail with the full decode. */
            uint32_t target = d.total_frames / 2;
            uint32_t actual = 0;
            CHECK(v2d__decoder_seek(&d, target, &actual) == 0);
            if (d.type == V2D_DEC_QOA) {
                CHECK(actual == (target / 5120u) * 5120u);
            } else {
                CHECK(actual == target);
            }
            size_t tail_count = (size_t)(d.total_frames - actual) * d.channels;
            int16_t *tail = (int16_t *)__real_malloc(tail_count * sizeof(int16_t));
            size_t tdone = 0;
            while (tdone < tail_count) {
                int n = v2d__decoder_read(&d, tail + tdone, 1024);
                if (n <= 0) break;
                tdone += (size_t)n * d.channels;
            }
            CHECK(tdone == tail_count);
            CHECK(memcmp(tail, pcm + (size_t)actual * d.channels,
                         tail_count * sizeof(int16_t)) == 0);
            __real_free(tail);
            __real_free(pcm);
            v2d__decoder_close(&d);
            free(data);
        }

        /* Error paths. */
        const char *bad[] = { "bad.ogg", "bad.mp3", "bad.qoa", "six_channel.ogg" };
        for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
            int size = 0;
            unsigned char *data = read_fixture("music", bad[i], &size);
            V2dDecoder d;
            CHECK(v2d__decoder_open(&d, ext_of(bad[i]), data, size) < 0);
            free(data);
        }
        int size = 0;
        unsigned char *data = read_fixture("music", "tone48k_s16_mono.wav", &size);
        V2dDecoder d;
        CHECK(v2d__decoder_open(&d, ".flac", data, size) < 0);
        CHECK(v2d__decoder_open(&d, NULL, data, size) < 0);
        CHECK(v2d__decoder_open(&d, ".wav", NULL, 0) < 0);
        free(data);
    }

    /* ---- S09-T2/T3: WAV music playback, time, pause/resume, seek, volume/pan/pitch ---- */
    reset_audio();
    int16_t *ref = NULL;
    uint32_t ref_frames = 0;
    unsigned ref_ch = 0;
    CHECK(load_ref_wav("tone48k_s16_mono.wav", &ref, &ref_frames, &ref_ch) == 0);
    CHECK(ref_frames == 24000 && ref_ch == 1);
    {
        int size = 0;
        unsigned char *data = read_fixture("music", "tone48k_s16_mono.wav", &size);
        Music m = LoadMusicStreamFromMemory(".wav", data, size);
        CHECK(IsMusicValid(m));
        CHECK(m.frameCount == 24000 && m.stream.sampleRate == 48000 && m.stream.sampleSize == 16 &&
              m.stream.channels == 1 && m.stream.processor == NULL);
        CHECK(m.looping == true);
        CHECK(m.ctxType == V2D_DEC_WAV && m.ctxData != NULL);
        CHECK_NEAR(GetMusicTimeLength(m), 0.5f, 1e-4f);
        CHECK(GetMusicTimePlayed(m) == 0.0f);
        CHECK(!IsMusicStreamPlaying(m));
        free(data);

        music_start(m);
        CHECK(IsMusicStreamPlaying(m));
        render(s_out, 64);
        CHECK(s_out[40 * 2] == (int16_t)lrintf((float)ref[40] * 0.70710678f));
        CHECK(s_out[40 * 2 + 1] == s_out[40 * 2]);
        CHECK_NEAR(GetMusicTimePlayed(m), 64.0f / 48000.0f, 2e-4f);

        /* Play while playing is a no-op (does not restart). */
        PlayMusicStream(m);
        render(s_out, 8);
        CHECK_NEAR(GetMusicTimePlayed(m), 72.0f / 48000.0f, 2e-4f);

        /* Pause freezes output and time; resume continues. */
        PauseMusicStream(m);
        CHECK(!IsMusicStreamPlaying(m));
        render(s_out, 16);
        for (int i = 0; i < 32; i++) CHECK(s_out[i] == 0);
        CHECK_NEAR(GetMusicTimePlayed(m), 72.0f / 48000.0f, 2e-4f);
        ResumeMusicStream(m);
        CHECK(IsMusicStreamPlaying(m));
        render(s_out, 8);
        CHECK(s_out[0] != 0);

        /* Seek to 0.25 s with volume 0.5 / pan -1 (voice keeps full gain, no new attack). */
        SetMusicVolume(m, 0.5f);
        SetMusicPan(m, -1.0f);
        SeekMusicStream(m, 0.25f);
        render_discard(1); /* syncs epoch: frames_played = 12000 */
        v2d__audio_music_service();
        CHECK_NEAR(GetMusicTimePlayed(m), 12000.0f / 48000.0f, 2e-4f);
        render(s_out, 64);
        int16_t exp = (int16_t)lrintf((float)ref[12000 + 40] * 0.5f);
        CHECK(abs((int)s_out[40 * 2] - (int)exp) <= 1);
        CHECK(s_out[40 * 2 + 1] == 0);
        CHECK_NEAR(GetMusicTimePlayed(m), (12000.0f + 64.0f) / 48000.0f, 2e-4f);

        /* Pan +1 swaps channels. */
        SetMusicPan(m, 1.0f);
        v2d__audio_music_service();
        render(s_out, 8);
        CHECK(s_out[7 * 2] == 0 && s_out[7 * 2 + 1] != 0);

        /* Pitch 2.0 consumes source frames twice as fast. */
        SetMusicPan(m, -1.0f);
        SeekMusicStream(m, 0.25f);
        render_discard(1);
        v2d__audio_music_service();
        SetMusicPitch(m, 2.0f);
        render(s_out, 64);
        CHECK_NEAR(GetMusicTimePlayed(m), (12000.0f + 128.0f) / 48000.0f, 3e-4f);
        SetMusicPitch(m, 1.0f);

        /* Clamps. */
        SetMusicVolume(m, 9.0f);
        SetMusicPan(m, -9.0f);
        SetMusicPitch(m, 0.0f); /* ignored */
        SeekMusicStream(m, -5.0f);
        render_discard(1);
        v2d__audio_music_service();
        CHECK_NEAR(GetMusicTimePlayed(m), 0.0f, 2e-4f);
        SetMusicVolume(m, 1.0f);
        SetMusicPan(m, 0.0f);

        /* Stop resets time and playback; Play from stopped restarts at 0. */
        StopMusicStream(m);
        CHECK(!IsMusicStreamPlaying(m));
        CHECK(GetMusicTimePlayed(m) == 0.0f);
        render(s_out, 8);
        for (int i = 0; i < 16; i++) CHECK(s_out[i] == 0);
        music_start(m);
        CHECK(IsMusicStreamPlaying(m));
        render(s_out, 64);
        CHECK(s_out[40 * 2] == (int16_t)lrintf((float)ref[40] * 0.70710678f));

        /* Unload while playing. */
        UnloadMusicStream(m);
        CHECK(!IsMusicValid(m));
        CHECK(!IsMusicStreamPlaying(m));
        Music stale = m;
        PlayMusicStream(stale);
        PauseMusicStream(stale);
        ResumeMusicStream(stale);
        StopMusicStream(stale);
        SeekMusicStream(stale, 1.0f);
        SetMusicVolume(stale, 0.5f);
        SetMusicPitch(stale, 2.0f);
        SetMusicPan(stale, 0.5f);
        UpdateMusicStream(stale);
        CHECK(GetMusicTimeLength(stale) == 0.0f);
        CHECK(GetMusicTimePlayed(stale) == 0.0f);
        V2dAudioStats st;
        v2d_audio_stats(&st);
        CHECK(st.music_live == 0);
        CHECK(st.music_mem_used == 0);
        CHECK(st.music_mem_peak > 0);
    }

    /* ---- Loop wrap and non-looping natural end ---- */
    reset_audio();
    {
        int size = 0;
        unsigned char *data = read_fixture("music", "tone48k_s16_mono.wav", &size);
        Music m = LoadMusicStreamFromMemory(".wav", data, size);
        free(data);
        music_start(m);
        SeekMusicStream(m, 0.49f); /* frame 23520, 480 frames before the end */
        render_discard(1);
        v2d__audio_music_service();
        int16_t last = 0;
        int nonzero_after_wrap = 0;
        for (int i = 0; i < 12; i++) {
            render(s_out, 512);
            if (i >= 2) {
                for (int k = 0; k < 512; k++) {
                    if (s_out[k * 2] != 0) nonzero_after_wrap = 1;
                }
            }
            last = s_out[511 * 2];
            v2d__audio_music_service();
        }
        (void)last;
        CHECK(IsMusicStreamPlaying(m));
        CHECK(nonzero_after_wrap);
        float played = GetMusicTimePlayed(m);
        CHECK(played >= 0.0f && played < 0.5f);
        V2dAudioStats st;
        v2d_audio_stats(&st);
        CHECK(st.music_underruns == 0);
        UnloadMusicStream(m);
    }
    {
        int size = 0;
        unsigned char *data = read_fixture("music", "tone22k_s16_mono.wav", &size);
        Music m = LoadMusicStreamFromMemory(".wav", data, size);
        free(data);
        m.looping = false;
        UpdateMusicStream(m);
        music_start(m);
        int iterations = 0;
        for (; iterations < 80 && IsMusicStreamPlaying(m); iterations++) {
            render(s_out, 512);
            v2d__audio_music_service();
        }
        CHECK(!IsMusicStreamPlaying(m));
        CHECK(iterations >= 45 && iterations < 50);
        CHECK(GetMusicTimePlayed(m) == 0.0f);
        V2dAudioStats st;
        v2d_audio_stats(&st);
        CHECK(st.music_underruns == 0);
        UnloadMusicStream(m);
    }

    /* ---- OGG / MP3 / QOA music + QOA seek quantization + stereo ---- */
    {
        struct {
            const char *name;
            uint32_t frames;
            uint32_t rate;
            uint32_t channels;
        } tracks[] = {
            { "tone48k_s16_mono.ogg", 24000, 48000, 1 },
            { "tone48k_s16_mono.mp3", 24000, 48000, 1 },
            { "tone48k_s16_mono.qoa", 24000, 48000, 1 },
            { "tone44k_s16_stereo.ogg", 22050, 44100, 2 },
            { "tone44k_s16_stereo.mp3", 22050, 44100, 2 },
            { "tone22k_s16_mono.qoa", 11025, 22050, 1 },
        };
        for (unsigned i = 0; i < sizeof(tracks) / sizeof(tracks[0]); i++) {
            reset_audio();
            int size = 0;
            unsigned char *data = read_fixture("music", tracks[i].name, &size);
            Music m = LoadMusicStreamFromMemory(ext_of(tracks[i].name), data, size);
            free(data);
            CHECK(IsMusicValid(m));
            CHECK(m.frameCount == tracks[i].frames && m.stream.sampleRate == tracks[i].rate &&
                  m.stream.channels == tracks[i].channels);
            CHECK_NEAR(GetMusicTimeLength(m), (float)tracks[i].frames / (float)tracks[i].rate,
                       1e-4f);
            music_start(m);
            CHECK(IsMusicStreamPlaying(m));
            render(s_out, 64);
            long sum = 0;
            for (int k = 32; k < 64; k++) {
                sum += abs((int)s_out[k * 2]);
                sum += abs((int)s_out[k * 2 + 1]);
            }
            CHECK(sum > 1000);
            if (strstr(tracks[i].name, ".qoa")) {
                float half = 0.25f;
                SeekMusicStream(m, half);
                render_discard(1);
                v2d__audio_music_service();
                /* QOA seeks to the 5120-sample frame boundary. */
                uint32_t target = (uint32_t)(0.25f * (float)tracks[i].rate);
                uint32_t quant = (target / 5120u) * 5120u;
                CHECK_NEAR(GetMusicTimePlayed(m), (float)quant / (float)tracks[i].rate, 2e-4f);
            }
            UnloadMusicStream(m);
            CHECK(!IsMusicValid(m));
        }
    }

    /* ---- LoadMusicStream(path), invalid files, registry limit ---- */
    reset_audio();
    {
        char path[512];
        snprintf(path, sizeof(path), "%s/music/tone44k_s16_stereo.ogg", V2D_FIXTURE_DIR);
        Music fm = LoadMusicStream(path);
        CHECK(IsMusicValid(fm));
        CHECK(fm.frameCount == 22050 && fm.stream.sampleRate == 44100 && fm.stream.channels == 2);
        UnloadMusicStream(fm);
        Music missing = LoadMusicStream("/nonexistent/music.ogg");
        CHECK(!IsMusicValid(missing));

        const char *bad[] = { "bad.ogg", "bad.mp3", "bad.qoa", "six_channel.ogg" };
        for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
            int size = 0;
            unsigned char *data = read_fixture("music", bad[i], &size);
            Music bm = LoadMusicStreamFromMemory(ext_of(bad[i]), data, size);
            CHECK(!IsMusicValid(bm));
            free(data);
        }
        int size = 0;
        unsigned char *data = read_fixture("music", "tone48k_s16_mono.wav", &size);
        Music wrong_ext = LoadMusicStreamFromMemory(".flac", data, size);
        CHECK(!IsMusicValid(wrong_ext));
        Music null_m = LoadMusicStreamFromMemory(".wav", NULL, 0);
        CHECK(!IsMusicValid(null_m));
        free(data);

        Music slots[V2D_AUDIO_MAX_MUSIC];
        for (int i = 0; i < V2D_AUDIO_MAX_MUSIC; i++) {
            int s2 = 0;
            unsigned char *d2 = read_fixture("music", "tone48k_s16_mono.ogg", &s2);
            slots[i] = LoadMusicStreamFromMemory(".ogg", d2, s2);
            free(d2);
            CHECK(IsMusicValid(slots[i]));
        }
        CHECK(V2D_AUDIO_MAX_MUSIC == 8);
        int s3 = 0;
        unsigned char *d3 = read_fixture("music", "tone48k_s16_mono.ogg", &s3);
        Music extra = LoadMusicStreamFromMemory(".ogg", d3, s3);
        CHECK(!IsMusicValid(extra));
        free(d3);
        Music old = slots[2];
        UnloadMusicStream(old);
        int s4 = 0;
        unsigned char *d4 = read_fixture("music", "tone48k_s16_mono.ogg", &s4);
        Music reuse = LoadMusicStreamFromMemory(".ogg", d4, s4);
        free(d4);
        CHECK(IsMusicValid(reuse));
        CHECK(reuse.stream.buffer != old.stream.buffer);
        for (int i = 0; i < V2D_AUDIO_MAX_MUSIC; i++) {
            if (i != 2) UnloadMusicStream(slots[i]);
        }
        UnloadMusicStream(reuse);
        V2dAudioStats st;
        v2d_audio_stats(&st);
        CHECK(st.music_live == 0);
    }

    /* ---- Underrun: render faster than service ---- */
    reset_audio();
    {
        int size = 0;
        unsigned char *data = read_fixture("music", "tone48k_s16_mono.wav", &size);
        Music m = LoadMusicStreamFromMemory(".wav", data, size);
        free(data);
        PlayMusicStream(m);
        render_discard(1); /* epoch sync */
        v2d__audio_music_service(); /* one chunk = 4096 frames */
        for (int i = 0; i < 10; i++) render_discard(512); /* 5120 frames without servicing */
        V2dAudioStats st;
        v2d_audio_stats(&st);
        CHECK(st.music_underruns >= 1);
        CHECK(IsMusicStreamPlaying(m));
        v2d__audio_music_service();
        render(s_out, 64);
        long sum = 0;
        for (int k = 0; k < 64; k++) sum += abs((int)s_out[k * 2]);
        CHECK(sum > 0);
        UnloadMusicStream(m);
        v2d_audio_stats(&st);
        CHECK(st.music_live == 0);
        CHECK(st.music_underruns >= 1); /* total preserved after unload */
        CHECK(st.music_mem_used == 0);
    }

    /* ---- Zero allocations in service + render path ---- */
    reset_audio();
    {
        int size = 0;
        unsigned char *data = read_fixture("music", "tone48k_s16_mono.wav", &size);
        Music m = LoadMusicStreamFromMemory(".wav", data, size);
        free(data);
        PlayMusicStream(m);
        render_discard(1);
        v2d__audio_music_service();
        s_alloc_calls = 0;
        s_alloc_counting = 1;
        for (int i = 0; i < 10; i++) {
            v2d__audio_process_commands();
            v2d__audio_music_service();
            v2d__audio_render(s_out, 256);
        }
        s_alloc_counting = 0;
        CHECK(s_alloc_calls == 0);
        CHECK(IsMusicStreamPlaying(m));
        UnloadMusicStream(m);
    }

    __real_free(ref);
    v2d__audio_core_shutdown();

    if (s_failures) {
        fprintf(stderr, "test_music: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_music: ok\n");
    return 0;
}
