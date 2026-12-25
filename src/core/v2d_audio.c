#include "v2d_audio.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "v2d_mixer.h"
#include "dr_wav.h"

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));
extern unsigned char *LoadFileData(const char *fileName, int *dataSize) __attribute__((weak));
extern void UnloadFileData(unsigned char *data) __attribute__((weak));
extern const V2dAudioPlatformOps *v2d__platform_audio_ops(void);

static void audio_log(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

/* ---- audio block allocator (16-byte aligned chunks, first-fit with merge) ---- */

typedef struct V2dAudioChunk {
    uint32_t off;
    uint32_t size;
    int used;
} V2dAudioChunk;

#define V2D_AUDIO_MAX_CHUNKS 128

typedef struct V2dAudioHeap {
    uint8_t *base;
    size_t bytes;
    int chunk_count;
    V2dAudioChunk chunks[V2D_AUDIO_MAX_CHUNKS];
    uint32_t used;
    uint32_t peak;
} V2dAudioHeap;

static uint32_t heap_used(const V2dAudioHeap *h)
{
    return h->used;
}

static void heap_refresh_peak(V2dAudioHeap *h)
{
    uint32_t u = 0;
    for (int i = 0; i < h->chunk_count; i++) {
        if (h->chunks[i].used) u += h->chunks[i].size;
    }
    h->used = u;
    if (u > h->peak) h->peak = u;
}

static void *heap_alloc(V2dAudioHeap *h, size_t size)
{
    if (!h->base || size == 0) return NULL;
    uint32_t need = (uint32_t)((size + 15u) & ~(size_t)15u);
    for (int i = 0; i < h->chunk_count; i++) {
        V2dAudioChunk *c = &h->chunks[i];
        if (c->used || c->size < need) continue;
        if (c->size == need) {
            c->used = 1;
        } else {
            if (h->chunk_count >= V2D_AUDIO_MAX_CHUNKS) continue;
            for (int j = h->chunk_count; j > i + 1; j--) h->chunks[j] = h->chunks[j - 1];
            h->chunks[i + 1].off = c->off + need;
            h->chunks[i + 1].size = c->size - need;
            h->chunks[i + 1].used = 0;
            c->size = need;
            c->used = 1;
            h->chunk_count++;
        }
        heap_refresh_peak(h);
        return h->base + c->off;
    }
    return NULL;
}

static void heap_free(V2dAudioHeap *h, void *ptr)
{
    if (!h->base || !ptr) return;
    uintptr_t off = (uintptr_t)((uint8_t *)ptr - h->base);
    for (int i = 0; i < h->chunk_count; i++) {
        V2dAudioChunk *c = &h->chunks[i];
        if (c->used && (uintptr_t)c->off == off) {
            c->used = 0;
            /* Merge with the next free chunk, then with the previous. */
            if (i + 1 < h->chunk_count && !h->chunks[i + 1].used) {
                c->size += h->chunks[i + 1].size;
                for (int j = i + 1; j < h->chunk_count - 1; j++) h->chunks[j] = h->chunks[j + 1];
                h->chunk_count--;
            }
            if (i > 0 && !h->chunks[i - 1].used) {
                h->chunks[i - 1].size += c->size;
                for (int j = i; j < h->chunk_count - 1; j++) h->chunks[j] = h->chunks[j + 1];
                h->chunk_count--;
            }
            heap_refresh_peak(h);
            return;
        }
    }
}

static void heap_init(V2dAudioHeap *h, void *block, size_t bytes)
{
    memset(h, 0, sizeof(*h));
    h->base = (uint8_t *)block;
    h->bytes = bytes;
    if (block && bytes > 0) {
        h->chunks[0].off = 0;
        h->chunks[0].size = (uint32_t)bytes;
        h->chunks[0].used = 0;
        h->chunk_count = 1;
    }
}

/* ---- sound registry / commands ---- */

typedef struct V2dAudioSound {
    int used;
    int alive;
    uint8_t channels;
    uint16_t gen;
    int16_t *pcm;
    uint32_t frames;
    uint32_t rate;
    float volume;
    float pitch;
    float pan;
    volatile int playing;
    volatile int paused;
    int loop;
    uint32_t loop_start;
    uint32_t loop_end;
} V2dAudioSound;

enum {
    CMD_NONE = 0,
    CMD_PLAY = 1,
    CMD_STOP = 2,
    CMD_PAUSE = 3,
    CMD_RESUME = 4,
    CMD_SET_VOLUME = 5,
    CMD_SET_PITCH = 6,
    CMD_SET_PAN = 7,
    CMD_SET_MASTER = 8,
    CMD_FREE_SOUND = 9
};

typedef struct V2dAudioCmd {
    uint32_t op;
    uint32_t slot_gen;
    float arg;
    uint32_t pad;
} V2dAudioCmd;

static struct {
    int attached;
    int threaded;
    int ready;
    volatile int stop;
    V2dAudioHeap heap;
    V2dAudioSound sounds[V2D_AUDIO_MAX_SOUNDS];
    uint16_t gen_next[V2D_AUDIO_MAX_SOUNDS];
    V2dMixer mixer;
    float master;
    V2dAudioCmd cmds[V2D_AUDIO_CMD_QUEUE];
    volatile uint32_t ring_write;
    volatile uint32_t ring_read;
    uint32_t sounds_loaded;
    uint32_t sounds_freed;
    volatile uint32_t free_pending;
    volatile uint32_t free_ack;
    volatile uint32_t buffers;
    volatile uint32_t frames;
    volatile uint32_t mix_sum_us;
    volatile uint32_t mix_count;
    volatile uint32_t mix_max_us;
    volatile uint32_t xruns;
    volatile uint32_t output_errors;
    volatile uint32_t reopens;
} s;

static const V2dAudioPlatformOps *s_ops;

int v2d__audio_core_attach(void *block, size_t bytes)
{
    if (!block || bytes == 0) return -1;
    memset(&s, 0, sizeof(s));
    heap_init(&s.heap, block, bytes);
    v2d__mixer_init(&s.mixer);
    s.master = 1.0f;
    s.mixer.master = 1.0f;
    s.attached = 1;
    return 0;
}

void v2d__audio_core_shutdown(void)
{
    memset(&s, 0, sizeof(s));
}

void v2d__audio_set_thread_mode(int threaded)
{
    s.threaded = threaded ? 1 : 0;
}

void v2d__audio_request_shutdown(void)
{
    s.stop = 1;
}

int v2d__audio_stop_requested(void)
{
    return s.stop;
}

uint32_t v2d__audio_cmd_push_raw(uint32_t op, uint32_t slot_gen, float arg)
{
    uint32_t w = __atomic_load_n(&s.ring_write, __ATOMIC_RELAXED);
    uint32_t r = __atomic_load_n(&s.ring_read, __ATOMIC_ACQUIRE);
    if (w - r >= V2D_AUDIO_CMD_QUEUE) return 1u;
    V2dAudioCmd *c = &s.cmds[w & (V2D_AUDIO_CMD_QUEUE - 1u)];
    c->op = op;
    c->slot_gen = slot_gen;
    c->arg = arg;
    c->pad = 0;
    __atomic_store_n(&s.ring_write, w + 1u, __ATOMIC_RELEASE);
    return 0u;
}

int v2d__audio_cmd_pop_raw(uint32_t *op, uint32_t *slot_gen, float *arg)
{
    uint32_t r = __atomic_load_n(&s.ring_read, __ATOMIC_RELAXED);
    uint32_t w = __atomic_load_n(&s.ring_write, __ATOMIC_ACQUIRE);
    if (r == w) return 0;
    V2dAudioCmd *c = &s.cmds[r & (V2D_AUDIO_CMD_QUEUE - 1u)];
    if (op) *op = c->op;
    if (slot_gen) *slot_gen = c->slot_gen;
    if (arg) *arg = c->arg;
    __atomic_store_n(&s.ring_read, r + 1u, __ATOMIC_RELEASE);
    return 1;
}

static void audio_send(uint32_t op, int slot, uint16_t gen, float arg)
{
    if (!s.attached) return;
    uint32_t slot_gen = ((uint32_t)gen << 16) | (uint32_t)(slot & 0xFFFF);
    for (int tries = 0; tries < 100000; tries++) {
        if (v2d__audio_cmd_push_raw(op, slot_gen, arg) == 0u) break;
        if (!s.threaded) {
            v2d__audio_process_commands();
        } else if (s_ops && s_ops->sleep_ms) {
            s_ops->sleep_ms(s_ops->ctx, 1);
        } else {
            v2d__audio_process_commands();
        }
    }
    if (!s.threaded) v2d__audio_process_commands();
}

void v2d__audio_process_commands(void)
{
    if (!s.attached) return;
    uint32_t op = 0, slot_gen = 0;
    float arg = 0.0f;
    while (v2d__audio_cmd_pop_raw(&op, &slot_gen, &arg)) {
        int slot = (int)(slot_gen & 0xFFFFu);
        uint16_t gen = (uint16_t)(slot_gen >> 16);
        V2dAudioSound *snd = (slot >= 0 && slot < V2D_AUDIO_MAX_SOUNDS) ? &s.sounds[slot] : NULL;
        int valid = snd && snd->used && snd->alive && snd->gen == gen;
        switch (op) {
        case CMD_PLAY:
            if (!valid || !snd->pcm || snd->frames == 0) break;
            snd->playing = 1;
            snd->paused = 0;
            v2d__mixer_start_voice(&s.mixer, slot, gen, snd->pcm, snd->frames, snd->rate,
                                   snd->channels, snd->volume, snd->pitch, snd->pan, snd->loop,
                                   snd->loop_start, snd->loop_end, &snd->playing);
            break;
        case CMD_STOP:
            if (valid) {
                snd->playing = 0;
                snd->paused = 0;
            }
            v2d__mixer_stop_slot(&s.mixer, slot);
            break;
        case CMD_PAUSE:
            if (valid) {
                snd->paused = 1;
                v2d__mixer_pause_slot(&s.mixer, slot);
            }
            break;
        case CMD_RESUME:
            if (valid) {
                snd->paused = 0;
                v2d__mixer_resume_slot(&s.mixer, slot);
            }
            break;
        case CMD_SET_VOLUME:
            if (valid) v2d__mixer_set_volume(&s.mixer, slot, arg);
            break;
        case CMD_SET_PITCH:
            if (valid) v2d__mixer_set_pitch(&s.mixer, slot, arg);
            break;
        case CMD_SET_PAN:
            if (valid) v2d__mixer_set_pan(&s.mixer, slot, arg);
            break;
        case CMD_SET_MASTER:
            v2d__mixer_set_master(&s.mixer, arg);
            break;
        case CMD_FREE_SOUND:
            if (snd && snd->gen == gen) {
                snd->playing = 0;
                snd->paused = 0;
            }
            v2d__mixer_kill_slot(&s.mixer, slot);
            __atomic_add_fetch(&s.free_ack, 1u, __ATOMIC_SEQ_CST);
            break;
        default:
            break;
        }
    }
}

void v2d__audio_render(int16_t *out, int frames)
{
    if (!s.attached) {
        if (out && frames > 0) memset(out, 0, (size_t)frames * 2u * sizeof(int16_t));
        return;
    }
    v2d__mixer_render(&s.mixer, out, frames);
    __atomic_add_fetch(&s.buffers, 1u, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s.frames, (uint32_t)frames, __ATOMIC_RELAXED);
}

void v2d__audio_record_mix(uint32_t us)
{
    __atomic_add_fetch(&s.mix_sum_us, us, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s.mix_count, 1u, __ATOMIC_RELAXED);
    uint32_t cur = __atomic_load_n(&s.mix_max_us, __ATOMIC_RELAXED);
    while (us > cur &&
           !__atomic_compare_exchange_n(&s.mix_max_us, &cur, us, 0, __ATOMIC_RELAXED,
                                        __ATOMIC_RELAXED)) {
    }
    if (us > (uint32_t)((V2D_AUDIO_BUFFER_FRAMES * 1000000u) / V2D_AUDIO_SAMPLE_RATE)) {
        __atomic_add_fetch(&s.xruns, 1u, __ATOMIC_RELAXED);
    }
}

void v2d__audio_record_output_error(void)
{
    __atomic_add_fetch(&s.output_errors, 1u, __ATOMIC_RELAXED);
}

void v2d__audio_record_reopen(void)
{
    __atomic_add_fetch(&s.reopens, 1u, __ATOMIC_RELAXED);
}

static V2dAudioSound *sound_from_handle(Sound sound, int *slot_out, uint16_t *gen_out)
{
    uintptr_t h = (uintptr_t)sound.stream.buffer;
    if (h == 0u) return NULL;
    uint32_t slot = (uint32_t)(h & 0xFFFFu);
    uint32_t gen = (uint32_t)(h >> 16);
    if (slot == 0u || slot > V2D_AUDIO_MAX_SOUNDS || gen == 0u) return NULL;
    slot--;
    V2dAudioSound *snd = &s.sounds[slot];
    if (!snd->used || !snd->alive || snd->gen != (uint16_t)gen) return NULL;
    if (slot_out) *slot_out = (int)slot;
    if (gen_out) *gen_out = (uint16_t)gen;
    return snd;
}

/* ---- Wave API ---- */

static int lower_ext_is_wav(const char *file_type)
{
    if (!file_type) return 0;
    char ext[8];
    size_t n = strlen(file_type);
    if (n == 0 || n >= sizeof(ext)) return 0;
    for (size_t i = 0; i < n; i++) {
        char c = file_type[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        ext[i] = c;
    }
    ext[n] = '\0';
    return strcmp(ext, ".wav") == 0;
}

bool IsWaveValid(Wave wave)
{
    return wave.data != NULL && wave.frameCount > 0 && wave.sampleRate > 0 &&
           wave.sampleSize == 16 && (wave.channels == 1 || wave.channels == 2);
}

void UnloadWave(Wave wave)
{
    if (wave.data) free(wave.data);
}

static int wav_data_chunk_truncated(const unsigned char *d, int size)
{
    if (!d || size < 12) return 0;
    if (memcmp(d, "RIFF", 4) != 0 || memcmp(d + 8, "WAVE", 4) != 0) return 0;
    size_t off = 12;
    while (off + 8 <= (size_t)size) {
        const unsigned char *id = d + off;
        uint32_t csize = (uint32_t)d[off + 4] | ((uint32_t)d[off + 5] << 8) |
                         ((uint32_t)d[off + 6] << 16) | ((uint32_t)d[off + 7] << 24);
        size_t payload = off + 8;
        if (memcmp(id, "data", 4) == 0) {
            if (csize == 0u || csize == 0xFFFFFFFFu) return 0;
            return (uint64_t)csize > (uint64_t)((size_t)size - payload);
        }
        off = payload + (size_t)csize + (size_t)(csize & 1u);
    }
    return 0;
}

Wave LoadWaveFromMemory(const char *fileType, const unsigned char *fileData, int dataSize)
{
    Wave wave;
    memset(&wave, 0, sizeof(wave));
    if (!lower_ext_is_wav(fileType) || !fileData || dataSize <= 0) {
        audio_log(LOG_WARNING, "WAVE: LoadWaveFromMemory: unsupported type '%s' or empty data",
                  fileType ? fileType : "?");
        return wave;
    }
    if (wav_data_chunk_truncated(fileData, dataSize)) {
        audio_log(LOG_WARNING, "WAVE: truncated WAV data chunk");
        return wave;
    }

    drwav wav;
    memset(&wav, 0, sizeof(wav));
    if (!drwav_init_memory(&wav, fileData, (size_t)dataSize, NULL)) {
        audio_log(LOG_WARNING, "WAVE: Failed to load WAV data");
        return wave;
    }
    if (wav.channels != 1 && wav.channels != 2) {
        audio_log(LOG_WARNING, "WAVE: unsupported channel count %u (mono/stereo only)",
                  wav.channels);
        drwav_uninit(&wav);
        return wave;
    }
    if (wav.sampleRate == 0 || wav.totalPCMFrameCount == 0 ||
        wav.totalPCMFrameCount > 0x3FFFFFFull) {
        audio_log(LOG_WARNING, "WAVE: invalid WAV parameters (rate=%u frames=%llu)",
                  wav.sampleRate, (unsigned long long)wav.totalPCMFrameCount);
        drwav_uninit(&wav);
        return wave;
    }
    drwav_uint64 frames = wav.totalPCMFrameCount;
    size_t count = (size_t)frames * wav.channels;
    if (count > SIZE_MAX / sizeof(int16_t)) {
        drwav_uninit(&wav);
        return wave;
    }
    int16_t *pcm = (int16_t *)calloc(count, sizeof(int16_t));
    if (!pcm) {
        audio_log(LOG_WARNING, "WAVE: out of memory for %llu frames",
                  (unsigned long long)frames);
        drwav_uninit(&wav);
        return wave;
    }
    drwav_uint64 got = drwav_read_pcm_frames_s16(&wav, frames, pcm);
    drwav_uninit(&wav);
    if (got != frames) {
        audio_log(LOG_WARNING, "WAVE: truncated WAV (%llu of %llu frames)",
                  (unsigned long long)got, (unsigned long long)frames);
        free(pcm);
        return wave;
    }
    wave.frameCount = (unsigned int)frames;
    wave.sampleRate = wav.sampleRate;
    wave.sampleSize = 16;
    wave.channels = wav.channels;
    wave.data = pcm;
    return wave;
}

Wave LoadWave(const char *fileName)
{
    Wave wave;
    memset(&wave, 0, sizeof(wave));
    if (!fileName || !LoadFileData || !UnloadFileData) {
        audio_log(LOG_WARNING, "WAVE: LoadWave(%s): file I/O unavailable",
                  fileName ? fileName : "(null)");
        return wave;
    }
    int size = 0;
    unsigned char *data = LoadFileData(fileName, &size);
    if (!data || size <= 0) {
        audio_log(LOG_WARNING, "WAVE: Failed to read file: %s", fileName);
        if (data) UnloadFileData(data);
        return wave;
    }
    const char *ext = strrchr(fileName, '.');
    wave = LoadWaveFromMemory(ext ? ext : "", data, size);
    UnloadFileData(data);
    return wave;
}

/* ---- Sound API ---- */

Sound LoadSoundFromWave(Wave wave)
{
    Sound out;
    memset(&out, 0, sizeof(out));
    if (!IsWaveValid(wave)) {
        audio_log(LOG_WARNING, "SOUND: LoadSoundFromWave: invalid wave");
        return out;
    }
    if (!s.attached) {
        audio_log(LOG_WARNING, "SOUND: LoadSoundFromWave: audio core not initialized (InitAudioDevice)");
        return out;
    }
    size_t bytes = (size_t)wave.frameCount * wave.channels * sizeof(int16_t);
    int16_t *copy = (int16_t *)heap_alloc(&s.heap, bytes);
    if (!copy) {
        audio_log(LOG_WARNING, "SOUND: audio memory full (%u bytes requested, %u used)",
                  (unsigned int)bytes, (unsigned int)heap_used(&s.heap));
        return out;
    }
    memcpy(copy, wave.data, bytes);

    int slot = -1;
    for (int i = 0; i < V2D_AUDIO_MAX_SOUNDS; i++) {
        if (!s.sounds[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        audio_log(LOG_WARNING, "SOUND: sound registry full (%d slots)", V2D_AUDIO_MAX_SOUNDS);
        heap_free(&s.heap, copy);
        return out;
    }
    V2dAudioSound *snd = &s.sounds[slot];
    uint16_t gen = s.gen_next[slot];
    gen++;
    if (gen == 0) gen = 1;
    s.gen_next[slot] = gen;
    memset(snd, 0, sizeof(*snd));
    snd->used = 1;
    snd->alive = 1;
    snd->gen = gen;
    snd->channels = (uint8_t)wave.channels;
    snd->pcm = copy;
    snd->frames = wave.frameCount;
    snd->rate = wave.sampleRate;
    snd->volume = 1.0f;
    snd->pitch = 1.0f;
    snd->pan = 0.0f;
    snd->loop = 0;
    s.sounds_loaded++;

    uint32_t handle = ((uint32_t)gen << 16) | (uint32_t)(slot + 1);
    out.stream.buffer = (rAudioBuffer *)(uintptr_t)handle;
    out.stream.processor = NULL;
    out.stream.sampleRate = wave.sampleRate;
    out.stream.sampleSize = 16;
    out.stream.channels = wave.channels;
    out.frameCount = wave.frameCount;
    return out;
}

Sound LoadSound(const char *fileName)
{
    Wave wave = LoadWave(fileName);
    Sound sound = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return sound;
}

bool IsSoundValid(Sound sound)
{
    return sound_from_handle(sound, NULL, NULL) != NULL;
}

void UnloadSound(Sound sound)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioSound *snd = sound_from_handle(sound, &slot, &gen);
    if (!snd) return;
    int16_t *pcm = snd->pcm;
    snd->alive = 0;
    snd->playing = 0;
    snd->paused = 0;
    __atomic_add_fetch(&s.free_pending, 1u, __ATOMIC_SEQ_CST);
    audio_send(CMD_FREE_SOUND, slot, gen, 0.0f);

    if (s.threaded) {
        uint32_t target = __atomic_load_n(&s.free_pending, __ATOMIC_SEQ_CST);
        int waited = 0;
        while (__atomic_load_n(&s.free_ack, __ATOMIC_SEQ_CST) < target && waited < 50) {
            if (s_ops && s_ops->sleep_ms) s_ops->sleep_ms(s_ops->ctx, 1);
            else break;
            waited++;
        }
        if (__atomic_load_n(&s.free_ack, __ATOMIC_SEQ_CST) < target) {
            audio_log(LOG_WARNING, "SOUND: UnloadSound: mixer ack timeout; freeing anyway");
        }
    }

    heap_free(&s.heap, pcm);
    memset(snd, 0, sizeof(*snd));
    s.sounds_freed++;
    snd->gen = gen; /* keep for generation bump */
    s.gen_next[slot] = gen;
}

void PlaySound(Sound sound)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioSound *snd = sound_from_handle(sound, &slot, &gen);
    if (!snd) return;
    snd->playing = 1;
    snd->paused = 0;
    audio_send(CMD_PLAY, slot, gen, 1.0f);
}

void StopSound(Sound sound)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioSound *snd = sound_from_handle(sound, &slot, &gen);
    if (!snd) return;
    snd->playing = 0;
    snd->paused = 0;
    audio_send(CMD_STOP, slot, gen, 0.0f);
}

void PauseSound(Sound sound)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioSound *snd = sound_from_handle(sound, &slot, &gen);
    if (!snd) return;
    snd->paused = 1;
    audio_send(CMD_PAUSE, slot, gen, 0.0f);
}

void ResumeSound(Sound sound)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioSound *snd = sound_from_handle(sound, &slot, &gen);
    if (!snd) return;
    snd->paused = 0;
    audio_send(CMD_RESUME, slot, gen, 0.0f);
}

bool IsSoundPlaying(Sound sound)
{
    V2dAudioSound *snd = sound_from_handle(sound, NULL, NULL);
    if (!snd) return false;
    return snd->playing && !snd->paused;
}

void SetSoundVolume(Sound sound, float volume)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioSound *snd = sound_from_handle(sound, &slot, &gen);
    if (!snd) return;
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    snd->volume = volume;
    audio_send(CMD_SET_VOLUME, slot, gen, volume);
}

void SetSoundPitch(Sound sound, float pitch)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioSound *snd = sound_from_handle(sound, &slot, &gen);
    if (!snd || pitch <= 0.0f) return;
    if (pitch < 0.01f) pitch = 0.01f;
    if (pitch > 8.0f) pitch = 8.0f;
    snd->pitch = pitch;
    audio_send(CMD_SET_PITCH, slot, gen, pitch);
}

void SetSoundPan(Sound sound, float pan)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioSound *snd = sound_from_handle(sound, &slot, &gen);
    if (!snd) return;
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    snd->pan = pan;
    audio_send(CMD_SET_PAN, slot, gen, pan);
}

void v2d__audio_set_loop(Sound sound, int mode, unsigned int start, unsigned int end)
{
    V2dAudioSound *snd = sound_from_handle(sound, NULL, NULL);
    if (!snd) return;
    if (mode != V2D_MIX_LOOP_WHOLE && mode != V2D_MIX_LOOP_RANGE) {
        snd->loop = V2D_MIX_LOOP_NONE;
        return;
    }
    if (mode == V2D_MIX_LOOP_RANGE) {
        if (end > snd->frames) end = snd->frames;
        if (start >= end) {
            snd->loop = V2D_MIX_LOOP_NONE;
            return;
        }
        snd->loop_start = start;
        snd->loop_end = end;
    }
    snd->loop = mode;
}

/* ---- device API ---- */

void InitAudioDevice(void)
{
    if (s.ready) return;
    const V2dAudioPlatformOps *ops = v2d__platform_audio_ops();
    if (!ops || !ops->start) {
        audio_log(LOG_WARNING, "AUDIO: no platform audio device available");
        return;
    }
    s_ops = ops;
    if (ops->start(ops->ctx) < 0) {
        audio_log(LOG_WARNING, "AUDIO: Failed to initialize audio device");
        s_ops = NULL;
        return;
    }
    s.ready = 1;
    audio_log(LOG_INFO, "AUDIO: Device initialized successfully");
}

void CloseAudioDevice(void)
{
    if (!s.ready) {
        audio_log(LOG_WARNING, "AUDIO: Device could not be closed, not currently initialized");
        return;
    }
    s.ready = 0;
    if (s_ops && s_ops->stop_thread) s_ops->stop_thread(s_ops->ctx);
    V2dAudioStats st;
    v2d_audio_stats(&st);
    audio_log(LOG_INFO,
              "audio: sounds_live=%u loaded=%u voices_peak=%u buffers=%u mix_us avg/max=%u/%u xruns=%u errors=%u reopens=%u stolen=%u mem=%u/%u",
              st.sounds_live, st.sounds_loaded_total, st.voices_peak, st.buffers, st.mix_us_avg,
              st.mix_us_max, st.xruns, st.output_errors, st.reopens, st.stolen, st.mem_used,
              st.mem_peak);
    v2d__audio_core_shutdown();
    if (s_ops && s_ops->free_block) s_ops->free_block(s_ops->ctx);
    s_ops = NULL;
    audio_log(LOG_INFO, "AUDIO: Device closed successfully");
}

bool IsAudioDeviceReady(void)
{
    return s.ready != 0;
}

void SetMasterVolume(float volume)
{
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    s.master = volume;
    if (s.attached) audio_send(CMD_SET_MASTER, 0, 0, volume);
}

float GetMasterVolume(void)
{
    return s.master;
}

void v2d_audio_stats(V2dAudioStats *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!s.attached) return;
    for (int i = 0; i < V2D_AUDIO_MAX_SOUNDS; i++) {
        if (s.sounds[i].used && s.sounds[i].alive) out->sounds_live++;
    }
    out->sounds_loaded_total = s.sounds_loaded;
    out->sounds_freed_total = s.sounds_freed;
    out->voices_active = (unsigned int)v2d__mixer_active_voices(&s.mixer);
    out->voices_peak = s.mixer.voices_peak;
    out->buffers = __atomic_load_n(&s.buffers, __ATOMIC_RELAXED);
    out->frames = __atomic_load_n(&s.frames, __ATOMIC_RELAXED);
    uint32_t mc = __atomic_load_n(&s.mix_count, __ATOMIC_RELAXED);
    uint32_t ms = __atomic_load_n(&s.mix_sum_us, __ATOMIC_RELAXED);
    out->mix_us_avg = mc ? (ms / mc) : 0u;
    out->mix_us_max = __atomic_load_n(&s.mix_max_us, __ATOMIC_RELAXED);
    out->xruns = __atomic_load_n(&s.xruns, __ATOMIC_RELAXED);
    out->output_errors = __atomic_load_n(&s.output_errors, __ATOMIC_RELAXED);
    out->reopens = __atomic_load_n(&s.reopens, __ATOMIC_RELAXED);
    out->stolen = s.mixer.stolen;
    out->mem_used = s.heap.used;
    out->mem_peak = s.heap.peak;
}
