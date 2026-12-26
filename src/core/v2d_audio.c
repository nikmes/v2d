#include "v2d_audio.h"
#include "v2d.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "v2d_mixer.h"
#include "v2d_music.h"
#include "v2d_decoder.h"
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

/* ---- opaque audio handles: type in bits 24..25, gen in 8..23, slot+1 in 0..7 ---- */
enum {
    V2D_HANDLE_TYPE_SOUND = 1,
    V2D_HANDLE_TYPE_MUSIC = 2,
    V2D_HANDLE_TYPE_STREAM = 3
};

static uint32_t audio_handle_make(int type, int slot, uint16_t gen)
{
    return ((uint32_t)type << 24) | ((uint32_t)gen << 8) | (uint32_t)(slot + 1);
}

static int audio_handle_parse(uintptr_t h, int want_type, int *slot_out, uint16_t *gen_out)
{
    if (h == 0u || (h >> 24) != (uint32_t)want_type) return 0;
    uint32_t slot = (uint32_t)(h & 0xFFu);
    uint32_t gen = (uint32_t)((h >> 8) & 0xFFFFu);
    if (slot == 0u || gen == 0u) return 0;
    if (slot_out) *slot_out = (int)(slot - 1u);
    if (gen_out) *gen_out = (uint16_t)gen;
    return 1;
}

/* ---- audio block allocator (16-byte aligned chunks, first-fit with merge) ---- */

typedef struct V2dAudioChunk {
    uint32_t off;
    uint32_t size;
    int used;
} V2dAudioChunk;

#define V2D_AUDIO_MAX_CHUNKS 256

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
    int pcm_group;      /* PCM ownership group (shared by aliases) */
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

/* Decoded PCM shared by a sound and its aliases; freed when the last slot unloads. */
typedef struct V2dAudioPcmGroup {
    int used;
    int16_t *pcm;
    int refs;
} V2dAudioPcmGroup;

typedef struct V2dMusicSlot {
    int used;
    int alive;
    uint16_t gen;
    V2dMusicShared shared;
    V2dDecoder dec;
    uint8_t *compressed;
    uint32_t compressed_size;
    int16_t *scratch;
    uint32_t scratch_frames;
    float volume;
    float pitch;
    float pan;
    volatile int decode_closed;
    volatile int mix_freed;
} V2dMusicSlot;

enum { MCMD_NONE = 0, MCMD_SEEK = 1, MCMD_REWIND = 2, MCMD_UNLOAD = 3 };

typedef struct V2dMusicCmd {
    uint32_t op;
    uint32_t slot;
    uint32_t gen;
    uint32_t arg;
} V2dMusicCmd;

typedef struct V2dAudioStreamSlot {
    int used;
    int alive;
    uint16_t gen;
    int16_t *ring;
    uint32_t capacity_frames;
    uint32_t chunk_frames;
    int format;
    uint8_t bytes_per_sample;
    AudioCallback callback;
    volatile int has_callback;
    float volume;
    float pitch;
    float pan;
    V2dMusicShared shared;
} V2dAudioStreamSlot;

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
    CMD_FREE_SOUND = 9,
    CMD_MUSIC_PLAY = 10,
    CMD_MUSIC_STOP = 11,
    CMD_MUSIC_PAUSE = 12,
    CMD_MUSIC_RESUME = 13,
    CMD_MUSIC_SET_VOLUME = 14,
    CMD_MUSIC_SET_PITCH = 15,
    CMD_MUSIC_SET_PAN = 16,
    CMD_MUSIC_FREE = 17,
    CMD_STREAM_PLAY = 18,
    CMD_STREAM_STOP = 19,
    CMD_STREAM_PAUSE = 20,
    CMD_STREAM_RESUME = 21,
    CMD_STREAM_SET_VOLUME = 22,
    CMD_STREAM_SET_PITCH = 23,
    CMD_STREAM_SET_PAN = 24,
    CMD_STREAM_FREE = 25,
    CMD_SOUND_STOP_SYNC = 26,
    CMD_PROC_ATTACH = 27,
    CMD_PROC_DETACH = 28,
    CMD_MIXED_ATTACH = 29,
    CMD_MIXED_DETACH = 30,
    CMD_STREAM_SET_CALLBACK = 31
};

typedef struct V2dAudioCmd {
    uint32_t op;
    uint32_t slot_gen;
    float arg;
    uintptr_t ptr;
} V2dAudioCmd;

static struct {
    int attached;
    int threaded;
    int ready;
    volatile int stop;
    V2dAudioHeap heap;
    V2dAudioSound sounds[V2D_AUDIO_MAX_SOUNDS];
    uint16_t gen_next[V2D_AUDIO_MAX_SOUNDS];
    V2dAudioPcmGroup pcm_groups[V2D_AUDIO_MAX_SOUNDS];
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
    V2dMusicSlot music[V2D_AUDIO_MAX_MUSIC];
    uint16_t music_gen_next[V2D_AUDIO_MAX_MUSIC];
    uint32_t music_mixer_epoch[V2D_AUDIO_MAX_MUSIC];
    V2dMusicCmd mcmds[V2D_MUSIC_CMD_QUEUE];
    volatile uint32_t mwrite;
    volatile uint32_t mread;
    uint32_t music_mem_used;
    uint32_t music_mem_peak;
    uint32_t music_underruns_total;
    uint32_t music_decode_errors_total;
    volatile uint32_t music_mix_ack;
    V2dAudioStreamSlot streams[V2D_AUDIO_MAX_STREAMS];
    uint16_t stream_gen_next[V2D_AUDIO_MAX_STREAMS];
    volatile uint32_t stream_stop_pending;
    volatile uint32_t stream_stop_ack;
    uint32_t stream_underruns_total;
    volatile uint32_t ctrl_pending;
    volatile uint32_t ctrl_ack;
    int pool_logged;
} s;

static int g_stream_buffer_default = (int)V2D_AUDIO_STREAM_DEFAULT_CHUNK;

static void music_sync_epochs(void);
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
    for (int i = 0; i < V2D_AUDIO_MAX_MUSIC; i++) {
        V2dMusicSlot *m = &s.music[i];
        if (!m->used) continue;
        if (m->dec.type) v2d__decoder_close(&m->dec);
        free(m->compressed);
        free(m->scratch);
        if (m->shared.ring) heap_free(&s.heap, m->shared.ring);
    }
    for (int i = 0; i < V2D_AUDIO_MAX_STREAMS; i++) {
        if (s.streams[i].ring) heap_free(&s.heap, s.streams[i].ring);
    }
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

static uint32_t audio_cmd_try_push(uint32_t op, uint32_t slot_gen, float arg, uintptr_t ptr)
{
    uint32_t w = __atomic_load_n(&s.ring_write, __ATOMIC_RELAXED);
    uint32_t r = __atomic_load_n(&s.ring_read, __ATOMIC_ACQUIRE);
    if (w - r >= V2D_AUDIO_CMD_QUEUE) return 1u;
    V2dAudioCmd *c = &s.cmds[w & (V2D_AUDIO_CMD_QUEUE - 1u)];
    c->op = op;
    c->slot_gen = slot_gen;
    c->arg = arg;
    c->ptr = ptr;
    __atomic_store_n(&s.ring_write, w + 1u, __ATOMIC_RELEASE);
    return 0u;
}

uint32_t v2d__audio_cmd_push_raw(uint32_t op, uint32_t slot_gen, float arg)
{
    return audio_cmd_try_push(op, slot_gen, arg, 0u);
}

static int audio_cmd_pop(V2dAudioCmd *out)
{
    uint32_t r = __atomic_load_n(&s.ring_read, __ATOMIC_RELAXED);
    uint32_t w = __atomic_load_n(&s.ring_write, __ATOMIC_ACQUIRE);
    if (r == w) return 0;
    *out = s.cmds[r & (V2D_AUDIO_CMD_QUEUE - 1u)];
    __atomic_store_n(&s.ring_read, r + 1u, __ATOMIC_RELEASE);
    return 1;
}

int v2d__audio_cmd_pop_raw(uint32_t *op, uint32_t *slot_gen, float *arg)
{
    V2dAudioCmd c;
    if (!audio_cmd_pop(&c)) return 0;
    if (op) *op = c.op;
    if (slot_gen) *slot_gen = c.slot_gen;
    if (arg) *arg = c.arg;
    return 1;
}

static void audio_send_ptr(uint32_t op, int slot, uint16_t gen, float arg, uintptr_t ptr)
{
    if (!s.attached) return;
    uint32_t slot_gen = ((uint32_t)gen << 16) | (uint32_t)(slot & 0xFFFF);
    for (int tries = 0; tries < 100000; tries++) {
        if (audio_cmd_try_push(op, slot_gen, arg, ptr) == 0u) break;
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

static void audio_send(uint32_t op, int slot, uint16_t gen, float arg)
{
    audio_send_ptr(op, slot, gen, arg, 0u);
}

static int audio_ctrl_wait(uint32_t target, const char *what)
{
    if (!s.threaded) return __atomic_load_n(&s.ctrl_ack, __ATOMIC_SEQ_CST) >= target;
    int waited = 0;
    while (__atomic_load_n(&s.ctrl_ack, __ATOMIC_SEQ_CST) < target && waited < 50) {
        if (s_ops && s_ops->sleep_ms) s_ops->sleep_ms(s_ops->ctx, 1);
        else break;
        waited++;
    }
    if (__atomic_load_n(&s.ctrl_ack, __ATOMIC_SEQ_CST) < target) {
        audio_log(LOG_WARNING, "AUDIO: %s: mixer ack timeout; continuing", what);
        return 0;
    }
    return 1;
}

void v2d__audio_process_commands(void)
{
    if (!s.attached) return;
    V2dAudioCmd cmd;
    while (audio_cmd_pop(&cmd)) {
        uint32_t op = cmd.op;
        uint32_t slot_gen = cmd.slot_gen;
        float arg = cmd.arg;
        uintptr_t ptr = cmd.ptr;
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
            v2d__mixer_clear_processor_source(&s.mixer, slot);
            __atomic_add_fetch(&s.free_ack, 1u, __ATOMIC_SEQ_CST);
            break;
        case CMD_MUSIC_PLAY:
        case CMD_MUSIC_STOP:
        case CMD_MUSIC_PAUSE:
        case CMD_MUSIC_RESUME:
        case CMD_MUSIC_SET_VOLUME:
        case CMD_MUSIC_SET_PITCH:
        case CMD_MUSIC_SET_PAN:
        case CMD_MUSIC_FREE: {
            V2dMusicSlot *msl = (slot >= 0 && slot < V2D_AUDIO_MAX_MUSIC) ? &s.music[slot] : NULL;
            int mvalid = msl && msl->used && msl->alive && msl->gen == gen;
            switch (op) {
            case CMD_MUSIC_PLAY:
                if (mvalid) {
                    v2d__mixer_start_music(&s.mixer, slot, gen, &msl->shared, msl->volume,
                                           msl->pitch, msl->pan);
                }
                break;
            case CMD_MUSIC_STOP:
                v2d__mixer_kill_music(&s.mixer, slot);
                break;
            case CMD_MUSIC_PAUSE:
                if (mvalid) v2d__mixer_pause_music(&s.mixer, slot);
                break;
            case CMD_MUSIC_RESUME:
                if (mvalid) v2d__mixer_resume_music(&s.mixer, slot);
                break;
            case CMD_MUSIC_SET_VOLUME:
                if (mvalid) v2d__mixer_set_volume_music(&s.mixer, slot, arg);
                break;
            case CMD_MUSIC_SET_PITCH:
                if (mvalid) v2d__mixer_set_pitch_music(&s.mixer, slot, arg);
                break;
            case CMD_MUSIC_SET_PAN:
                if (mvalid) v2d__mixer_set_pan_music(&s.mixer, slot, arg);
                break;
            case CMD_MUSIC_FREE:
                v2d__mixer_kill_music(&s.mixer, slot);
                v2d__mixer_clear_processor_source(&s.mixer,
                                                  V2D_MIX_SRC_MUSIC_BASE + slot);
                if (msl && msl->gen == gen) msl->mix_freed = 1;
                __atomic_add_fetch(&s.music_mix_ack, 1u, __ATOMIC_SEQ_CST);
                break;
            default:
                break;
            }
            break;
        }
        case CMD_STREAM_PLAY:
        case CMD_STREAM_STOP:
        case CMD_STREAM_PAUSE:
        case CMD_STREAM_RESUME:
        case CMD_STREAM_SET_VOLUME:
        case CMD_STREAM_SET_PITCH:
        case CMD_STREAM_SET_PAN:
        case CMD_STREAM_FREE:
        case CMD_STREAM_SET_CALLBACK: {
            V2dAudioStreamSlot *ssl =
                (slot >= 0 && slot < V2D_AUDIO_MAX_STREAMS) ? &s.streams[slot] : NULL;
            int svalid = ssl && ssl->used && ssl->alive && ssl->gen == gen;
            int mix_slot = V2D_AUDIO_MAX_MUSIC + slot;
            switch (op) {
            case CMD_STREAM_PLAY:
                if (svalid && ssl->ring)
                    v2d__mixer_start_music(&s.mixer, mix_slot, gen, &ssl->shared,
                                           ssl->volume, ssl->pitch, ssl->pan);
                break;
            case CMD_STREAM_STOP:
                v2d__mixer_kill_music(&s.mixer, mix_slot);
                __atomic_add_fetch(&s.stream_stop_ack, 1u, __ATOMIC_SEQ_CST);
                break;
            case CMD_STREAM_PAUSE:
                if (svalid) v2d__mixer_pause_music(&s.mixer, mix_slot);
                break;
            case CMD_STREAM_RESUME:
                if (svalid) v2d__mixer_resume_music(&s.mixer, mix_slot);
                break;
            case CMD_STREAM_SET_VOLUME:
                if (svalid) v2d__mixer_set_volume_music(&s.mixer, mix_slot, arg);
                break;
            case CMD_STREAM_SET_PITCH:
                if (svalid) v2d__mixer_set_pitch_music(&s.mixer, mix_slot, arg);
                break;
            case CMD_STREAM_SET_PAN:
                if (svalid) v2d__mixer_set_pan_music(&s.mixer, mix_slot, arg);
                break;
            case CMD_STREAM_FREE:
                v2d__mixer_kill_music(&s.mixer, mix_slot);
                v2d__mixer_clear_processor_source(&s.mixer, V2D_MIX_SRC_STREAM_BASE + slot);
                __atomic_add_fetch(&s.stream_stop_ack, 1u, __ATOMIC_SEQ_CST);
                break;
            case CMD_STREAM_SET_CALLBACK:
                if (ssl && ssl->gen == gen) {
                    AudioCallback cb = (AudioCallback)ptr;
                    ssl->callback = cb;
                    __atomic_store_n(&ssl->has_callback, cb ? 1 : 0, __ATOMIC_RELEASE);
                    if (cb && __atomic_load_n(&ssl->shared.state, __ATOMIC_RELAXED) ==
                                  V2D_MUSIC_STOPPED) {
                        __atomic_store_n(&ssl->shared.write_pos, 0ull, __ATOMIC_RELAXED);
                        __atomic_store_n(&ssl->shared.read_pos, 0ull, __ATOMIC_RELAXED);
                        __atomic_store_n(&ssl->shared.frames_played, 0ull, __ATOMIC_RELAXED);
                        __atomic_store_n(&ssl->shared.primed, 0, __ATOMIC_RELAXED);
                    }
                }
                __atomic_add_fetch(&s.ctrl_ack, 1u, __ATOMIC_SEQ_CST);
                break;
            default:
                break;
            }
            break;
        }
        case CMD_SOUND_STOP_SYNC:
            if (valid) {
                snd->playing = 0;
                snd->paused = 0;
            }
            v2d__mixer_stop_slot_immediate(&s.mixer, slot);
            __atomic_add_fetch(&s.ctrl_ack, 1u, __ATOMIC_SEQ_CST);
            break;
        case CMD_PROC_ATTACH:
            if (v2d__mixer_attach_processor(&s.mixer, slot, (AudioCallback)ptr) != 0) {
                audio_log(LOG_WARNING,
                          "AUDIO: processor attach failed (source=%d, chain max %d)", slot,
                          V2D_MIX_MAX_PROCESSORS);
            }
            __atomic_add_fetch(&s.ctrl_ack, 1u, __ATOMIC_SEQ_CST);
            break;
        case CMD_PROC_DETACH:
            v2d__mixer_detach_processor(&s.mixer, slot, (AudioCallback)ptr);
            __atomic_add_fetch(&s.ctrl_ack, 1u, __ATOMIC_SEQ_CST);
            break;
        case CMD_MIXED_ATTACH:
            if (v2d__mixer_attach_mixed(&s.mixer, (AudioCallback)ptr) != 0) {
                audio_log(LOG_WARNING,
                          "AUDIO: mixed processor attach failed (chain max %d)",
                          V2D_MIX_MAX_PROCESSORS);
            }
            __atomic_add_fetch(&s.ctrl_ack, 1u, __ATOMIC_SEQ_CST);
            break;
        case CMD_MIXED_DETACH:
            v2d__mixer_detach_mixed(&s.mixer, (AudioCallback)ptr);
            __atomic_add_fetch(&s.ctrl_ack, 1u, __ATOMIC_SEQ_CST);
            break;
        default:
            break;
        }
    }
}

#define V2D_CB_MAX_FRAMES 512
static uint8_t s_cb_scratch[V2D_CB_MAX_FRAMES * 2 * 4];

static void stream_fill_callbacks(int frames)
{
    for (int i = 0; i < V2D_AUDIO_MAX_STREAMS; i++) {
        V2dAudioStreamSlot *sl = &s.streams[i];
        if (!sl->used || !sl->alive) continue;
        if (!__atomic_load_n(&sl->has_callback, __ATOMIC_ACQUIRE)) continue;
        AudioCallback cb = sl->callback;
        if (!cb) continue;
        if (__atomic_load_n(&sl->shared.state, __ATOMIC_RELAXED) != V2D_MUSIC_PLAYING) continue;
        uint32_t ch = (uint32_t)sl->shared.channels;
        uint32_t bps = sl->bytes_per_sample;
        if (!sl->ring || (ch != 1 && ch != 2) || (bps != 1 && bps != 2 && bps != 4)) continue;
        uint64_t w = __atomic_load_n(&sl->shared.write_pos, __ATOMIC_RELAXED);
        uint64_t r = __atomic_load_n(&sl->shared.read_pos, __ATOMIC_ACQUIRE);
        uint64_t used = (w > r) ? (w - r) : 0ull;
        if (used > sl->capacity_frames) used = sl->capacity_frames;
        uint64_t freef = sl->capacity_frames - used;
        if (freef == 0) continue;
        double want = ceil((double)frames * (double)sl->shared.rate * (double)sl->pitch /
                           (double)V2D_MIX_SAMPLE_RATE);
        if (want < 1.0) want = 1.0;
        uint64_t remaining = (uint64_t)want;
        if (remaining > freef) remaining = freef;
        size_t fb = (size_t)ch * bps;
        uint32_t mask = sl->capacity_frames - 1u;
        uint8_t *ring = (uint8_t *)sl->ring;
        while (remaining > 0u) {
            uint32_t n = (remaining > V2D_CB_MAX_FRAMES) ? V2D_CB_MAX_FRAMES
                                                         : (uint32_t)remaining;
            memset(s_cb_scratch, 0, (size_t)n * fb);
            cb((void *)s_cb_scratch, (unsigned int)n);
            uint32_t start = (uint32_t)(w & (uint64_t)mask);
            uint32_t first = sl->capacity_frames - start;
            if (first > n) first = n;
            memcpy(&ring[(size_t)start * fb], s_cb_scratch, (size_t)first * fb);
            if (n > first) {
                memcpy(&ring[0], s_cb_scratch + (size_t)first * fb, (size_t)(n - first) * fb);
            }
            w += n;
            remaining -= n;
        }
        __atomic_store_n(&sl->shared.write_pos, w, __ATOMIC_RELEASE);
        __atomic_store_n(&sl->shared.primed, 1, __ATOMIC_RELAXED);
    }
}

void v2d__audio_render(int16_t *out, int frames)
{
    if (!s.attached) {
        if (out && frames > 0) memset(out, 0, (size_t)frames * 2u * sizeof(int16_t));
        return;
    }
    V2D_PROF_BEGIN(V2D_PROF_SPAN_AUDIO_MIX);
    stream_fill_callbacks(frames);
    music_sync_epochs();
    v2d__mixer_render(&s.mixer, out, frames);
    V2D_PROF_END(V2D_PROF_SPAN_AUDIO_MIX);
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
    int slot = 0;
    uint16_t gen = 0;
    if (!audio_handle_parse((uintptr_t)sound.stream.buffer, V2D_HANDLE_TYPE_SOUND, &slot, &gen))
        return NULL;
    if (slot < 0 || slot >= V2D_AUDIO_MAX_SOUNDS) return NULL;
    V2dAudioSound *snd = &s.sounds[slot];
    if (!snd->used || !snd->alive || snd->gen != gen) return NULL;
    if (slot_out) *slot_out = slot;
    if (gen_out) *gen_out = gen;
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
    int group = -1;
    for (int i = 0; i < V2D_AUDIO_MAX_SOUNDS; i++) {
        if (!s.pcm_groups[i].used) {
            group = i;
            break;
        }
    }
    if (group < 0) {
        audio_log(LOG_WARNING, "SOUND: PCM group table full (%d groups)", V2D_AUDIO_MAX_SOUNDS);
        heap_free(&s.heap, copy);
        return out;
    }
    s.pcm_groups[group].used = 1;
    s.pcm_groups[group].pcm = copy;
    s.pcm_groups[group].refs = 1;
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
    snd->pcm_group = group;
    snd->frames = wave.frameCount;
    snd->rate = wave.sampleRate;
    snd->volume = 1.0f;
    snd->pitch = 1.0f;
    snd->pan = 0.0f;
    snd->loop = 0;
    s.sounds_loaded++;

    uint32_t handle = audio_handle_make(V2D_HANDLE_TYPE_SOUND, slot, gen);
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

Sound LoadSoundAlias(Sound source)
{
    Sound out;
    memset(&out, 0, sizeof(out));
    V2dAudioSound *src = sound_from_handle(source, NULL, NULL);
    if (!src || !src->pcm || src->frames == 0) {
        audio_log(LOG_WARNING, "SOUND: LoadSoundAlias: invalid source sound");
        return out;
    }
    int group = src->pcm_group;
    if (group < 0 || group >= V2D_AUDIO_MAX_SOUNDS || !s.pcm_groups[group].used ||
        s.pcm_groups[group].pcm != src->pcm) {
        audio_log(LOG_WARNING, "SOUND: LoadSoundAlias: source PCM group is invalid");
        return out;
    }
    int slot = -1;
    for (int i = 0; i < V2D_AUDIO_MAX_SOUNDS; i++) {
        if (!s.sounds[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        audio_log(LOG_WARNING, "SOUND: sound registry full (%d slots)", V2D_AUDIO_MAX_SOUNDS);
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
    snd->channels = src->channels;
    snd->pcm = src->pcm;
    snd->pcm_group = group;
    snd->frames = src->frames;
    snd->rate = src->rate;
    snd->volume = 1.0f;
    snd->pitch = 1.0f;
    snd->pan = 0.0f;
    snd->loop = 0;
    s.pcm_groups[group].refs++;
    s.sounds_loaded++;

    uint32_t handle = audio_handle_make(V2D_HANDLE_TYPE_SOUND, slot, gen);
    out.stream.buffer = (rAudioBuffer *)(uintptr_t)handle;
    out.stream.processor = NULL;
    out.stream.sampleRate = src->rate;
    out.stream.sampleSize = 16;
    out.stream.channels = src->channels;
    out.frameCount = src->frames;
    return out;
}

static void sound_unload(Sound sound)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioSound *snd = sound_from_handle(sound, &slot, &gen);
    if (!snd) return;
    int16_t *pcm = snd->pcm;
    int group = snd->pcm_group;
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

    int release_pcm = 1;
    if (group >= 0 && group < V2D_AUDIO_MAX_SOUNDS && s.pcm_groups[group].used &&
        s.pcm_groups[group].pcm == pcm && s.pcm_groups[group].refs > 0) {
        s.pcm_groups[group].refs--;
        if (s.pcm_groups[group].refs > 0) {
            release_pcm = 0;
        } else {
            s.pcm_groups[group].used = 0;
            s.pcm_groups[group].pcm = NULL;
        }
    }
    if (release_pcm) heap_free(&s.heap, pcm);
    memset(snd, 0, sizeof(*snd));
    s.sounds_freed++;
    snd->gen = gen; /* keep for generation bump */
    s.gen_next[slot] = gen;
}

void UnloadSound(Sound sound)
{
    sound_unload(sound);
}

void UnloadSoundAlias(Sound alias)
{
    sound_unload(alias);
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

void UpdateSound(Sound sound, const void *data, int frameCount)
{
    if (!data || frameCount <= 0) return;
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioSound *snd = sound_from_handle(sound, &slot, &gen);
    if (!snd || !snd->pcm || snd->frames == 0) return;
    if ((uint32_t)frameCount > snd->frames) {
        audio_log(LOG_WARNING, "SOUND: UpdateSound: frameCount %d exceeds sound frames %u; clamping",
                  frameCount, snd->frames);
        frameCount = (int)snd->frames;
    }
    snd->playing = 0;
    snd->paused = 0;
    if (s.attached) {
        uint32_t target = __atomic_add_fetch(&s.ctrl_pending, 1u, __ATOMIC_SEQ_CST);
        audio_send_ptr(CMD_SOUND_STOP_SYNC, slot, gen, 0.0f, 0u);
        audio_ctrl_wait(target, "UpdateSound");
    }
    memcpy(snd->pcm, data, (size_t)frameCount * snd->channels * sizeof(int16_t));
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


/* ---- music streaming (S09) ---- */

static int mcmd_push(uint32_t op, int slot, uint16_t gen, uint32_t arg)
{
    uint32_t w = __atomic_load_n(&s.mwrite, __ATOMIC_RELAXED);
    uint32_t r = __atomic_load_n(&s.mread, __ATOMIC_ACQUIRE);
    if (w - r >= V2D_MUSIC_CMD_QUEUE) return -1;
    V2dMusicCmd *c = &s.mcmds[w % V2D_MUSIC_CMD_QUEUE];
    c->op = op;
    c->slot = (uint32_t)slot;
    c->gen = gen;
    c->arg = arg;
    __atomic_store_n(&s.mwrite, w + 1u, __ATOMIC_RELEASE);
    return 0;
}

static int mcmd_pop(V2dMusicCmd *out)
{
    uint32_t r = __atomic_load_n(&s.mread, __ATOMIC_RELAXED);
    uint32_t w = __atomic_load_n(&s.mwrite, __ATOMIC_ACQUIRE);
    if (r == w) return 0;
    *out = s.mcmds[r % V2D_MUSIC_CMD_QUEUE];
    __atomic_store_n(&s.mread, r + 1u, __ATOMIC_RELEASE);
    return 1;
}

static void music_cmd_send(uint32_t op, int slot, uint16_t gen, uint32_t arg)
{
    if (!s.attached) return;
    for (int tries = 0; tries < 100000; tries++) {
        if (mcmd_push(op, slot, gen, arg) == 0) break;
        if (!s.threaded) {
            v2d__audio_music_service();
        } else if (s_ops && s_ops->sleep_ms) {
            s_ops->sleep_ms(s_ops->ctx, 1);
        } else {
            v2d__audio_music_service();
        }
    }
    if (!s.threaded) v2d__audio_music_service();
}

static void music_mem_add(uint32_t bytes)
{
    s.music_mem_used += bytes;
    if (s.music_mem_used > s.music_mem_peak) s.music_mem_peak = s.music_mem_used;
}

static void music_sync_epochs(void)
{
    for (int i = 0; i < V2D_AUDIO_MAX_MUSIC; i++) {
        V2dMusicSlot *m = &s.music[i];
        if (!m->used) continue;
        V2dMusicShared *ms = &m->shared;
        uint32_t ep = __atomic_load_n(&ms->epoch, __ATOMIC_ACQUIRE);
        if (ep != s.music_mixer_epoch[i]) {
            uint64_t sp = __atomic_load_n(&ms->seek_pos, __ATOMIC_RELAXED);
            __atomic_store_n(&ms->read_pos, sp, __ATOMIC_RELAXED);
            __atomic_store_n(&ms->frames_played, sp, __ATOMIC_RELAXED);
            s.music_mixer_epoch[i] = ep;
            v2d__mixer_music_epoch(&s.mixer, i, sp);
            __atomic_store_n(&ms->epoch_ack, ep, __ATOMIC_RELEASE);
        }
    }
}

int v2d__audio_music_busy(void)
{
    if (!s.attached) return 0;
    if (__atomic_load_n(&s.mwrite, __ATOMIC_ACQUIRE) != __atomic_load_n(&s.mread, __ATOMIC_RELAXED))
        return 1;
    for (int i = 0; i < V2D_AUDIO_MAX_MUSIC; i++) {
        V2dMusicSlot *m = &s.music[i];
        if (!m->used || !m->alive) continue;
        if (m->shared.state != V2D_MUSIC_STOPPED) return 1;
    }
    return 0;
}

void v2d__audio_music_service(void)
{
    if (!s.attached) return;
    V2D_PROF_BEGIN(V2D_PROF_SPAN_AUDIO_DECODE);

    V2dMusicCmd c;
    while (mcmd_pop(&c)) {
        if (c.slot >= V2D_AUDIO_MAX_MUSIC) continue;
        V2dMusicSlot *m = &s.music[c.slot];
        if (!m->used) continue;
        switch (c.op) {
        case MCMD_SEEK:
        case MCMD_REWIND:
            if (m->dec.type) {
                uint32_t target = (c.op == MCMD_REWIND) ? 0u : c.arg;
                if (target > m->shared.total_frames) target = m->shared.total_frames;
                uint32_t actual = 0;
                if (v2d__decoder_seek(&m->dec, target, &actual) == 0) {
                    __atomic_store_n(&m->shared.write_pos, (uint64_t)actual, __ATOMIC_RELAXED);
                    __atomic_store_n(&m->shared.seek_pos, (uint64_t)actual, __ATOMIC_RELAXED);
                    __atomic_store_n(&m->shared.eof, 0, __ATOMIC_RELAXED);
                    __atomic_store_n(&m->shared.primed, 0, __ATOMIC_RELAXED);
                    __atomic_add_fetch(&m->shared.epoch, 1u, __ATOMIC_RELEASE);
                } else {
                    __atomic_add_fetch(&m->shared.decode_errors, 1u, __ATOMIC_RELAXED);
                    __atomic_store_n(&m->shared.eof, 1, __ATOMIC_RELAXED);
                }
            }
            break;
        case MCMD_UNLOAD:
            if (m->dec.type) v2d__decoder_close(&m->dec);
            m->dec.type = 0;
            m->decode_closed = 1;
            break;
        default:
            break;
        }
    }

    for (int i = 0; i < V2D_AUDIO_MAX_MUSIC; i++) {
        V2dMusicSlot *m = &s.music[i];
        if (!m->used || !m->alive || !m->dec.type || !m->scratch) continue;
        V2dMusicShared *ms = &m->shared;
        int st = __atomic_load_n(&ms->state, __ATOMIC_RELAXED);
        if (st != V2D_MUSIC_PLAYING && st != V2D_MUSIC_PAUSED) continue;
        if (__atomic_load_n(&ms->epoch, __ATOMIC_ACQUIRE) !=
            __atomic_load_n(&ms->epoch_ack, __ATOMIC_ACQUIRE))
            continue;
        if (__atomic_load_n(&ms->eof, __ATOMIC_RELAXED)) continue;

        uint64_t w = __atomic_load_n(&ms->write_pos, __ATOMIC_RELAXED);
        uint64_t r = __atomic_load_n(&ms->read_pos, __ATOMIC_ACQUIRE);
        uint64_t used = (w > r) ? (w - r) : 0ull;
        if (used >= ms->capacity_frames) continue;
        uint32_t freef = (uint32_t)(ms->capacity_frames - used);
        uint32_t want = freef > V2D_MUSIC_DECODE_CHUNK ? V2D_MUSIC_DECODE_CHUNK : freef;
        if (want > m->scratch_frames) want = m->scratch_frames;
        int ch = ms->channels;
        uint32_t filled = 0;
        int eof = 0;
        int failed = 0;
        while (filled < want) {
            int got = v2d__decoder_read(&m->dec, m->scratch + (size_t)filled * (size_t)ch,
                                        (int)(want - filled));
            if (got < 0) {
                failed = 1;
                break;
            }
            if (got == 0) {
                if (__atomic_load_n(&ms->looping, __ATOMIC_RELAXED)) {
                    uint32_t actual = 0;
                    if (v2d__decoder_seek(&m->dec, 0, &actual) == 0) continue;
                    failed = 1;
                    break;
                }
                eof = 1;
                break;
            }
            filled += (uint32_t)got;
        }
        if (failed) {
            __atomic_add_fetch(&ms->decode_errors, 1u, __ATOMIC_RELAXED);
            __atomic_store_n(&ms->eof, 1, __ATOMIC_RELAXED);
            continue;
        }
        if (filled == 0) {
            if (eof) __atomic_store_n(&ms->eof, 1, __ATOMIC_RELAXED);
            continue;
        }
        uint32_t mask = ms->capacity_frames - 1u;
        for (uint32_t k = 0; k < filled; k++) {
            uint32_t idx = (uint32_t)((w + (uint64_t)k) & (uint64_t)mask);
            for (int cc = 0; cc < ch; cc++) {
                ms->ring[(size_t)idx * (size_t)ch + (size_t)cc] =
                    m->scratch[(size_t)k * (size_t)ch + (size_t)cc];
            }
        }
        __atomic_store_n(&ms->primed, 1, __ATOMIC_RELAXED);
        __atomic_store_n(&ms->write_pos, w + (uint64_t)filled, __ATOMIC_RELEASE);
        if (eof) __atomic_store_n(&ms->eof, 1, __ATOMIC_RELAXED);
    }
    V2D_PROF_END(V2D_PROF_SPAN_AUDIO_DECODE);
}

static V2dMusicSlot *music_from_handle(Music music, int *slot_out, uint16_t *gen_out)
{
    int slot = 0;
    uint16_t gen = 0;
    if (!audio_handle_parse((uintptr_t)music.stream.buffer, V2D_HANDLE_TYPE_MUSIC, &slot, &gen))
        return NULL;
    if (slot < 0 || slot >= V2D_AUDIO_MAX_MUSIC) return NULL;
    V2dMusicSlot *m = &s.music[slot];
    if (!m->used || !m->alive || m->gen != gen) return NULL;
    if (slot_out) *slot_out = slot;
    if (gen_out) *gen_out = gen;
    return m;
}

static Music music_load_owned(const char *ext, uint8_t *data, int size)
{
    Music out;
    memset(&out, 0, sizeof(out));
    int type = v2d__decoder_type_from_ext(ext);
    if (type == V2D_DEC_NONE || !data || size <= 0) {
        audio_log(LOG_WARNING, "MUSIC: unsupported music type '%s'", ext ? ext : "?");
        free(data);
        return out;
    }
    if ((uint32_t)size > V2D_MUSIC_MAX_COMPRESSED) {
        audio_log(LOG_WARNING, "MUSIC: compressed file too large (%d bytes, cap %u)", size,
                  (unsigned)V2D_MUSIC_MAX_COMPRESSED);
        free(data);
        return out;
    }
    if (!s.attached) {
        audio_log(LOG_WARNING, "MUSIC: audio core not initialized (InitAudioDevice)");
        free(data);
        return out;
    }
    int slot = -1;
    for (int i = 0; i < V2D_AUDIO_MAX_MUSIC; i++) {
        if (!s.music[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        audio_log(LOG_WARNING, "MUSIC: stream registry full (%d slots)", V2D_AUDIO_MAX_MUSIC);
        free(data);
        return out;
    }
    V2dDecoder dec;
    if (v2d__decoder_open(&dec, ext, data, size) < 0) {
        free(data);
        return out;
    }
    if (dec.channels < 1 || dec.channels > 2 || dec.rate == 0 || dec.total_frames == 0) {
        audio_log(LOG_WARNING, "MUSIC: unsupported stream parameters");
        v2d__decoder_close(&dec);
        free(data);
        return out;
    }
    int16_t *ring = (int16_t *)heap_alloc(&s.heap, V2D_MUSIC_RING_BYTES);
    int16_t *scratch = (int16_t *)malloc((size_t)V2D_MUSIC_DECODE_CHUNK * 2u * sizeof(int16_t));
    if (!ring || !scratch) {
        audio_log(LOG_WARNING, "MUSIC: out of memory for stream buffers");
        if (ring) heap_free(&s.heap, ring);
        free(scratch);
        v2d__decoder_close(&dec);
        free(data);
        return out;
    }

    V2dMusicSlot *m = &s.music[slot];
    memset(m, 0, sizeof(*m));
    uint16_t gen = s.music_gen_next[slot];
    gen++;
    if (gen == 0) gen = 1;
    s.music_gen_next[slot] = gen;
    m->used = 1;
    m->alive = 1;
    m->gen = gen;
    m->dec = dec;
    m->compressed = data;
    m->compressed_size = (uint32_t)size;
    m->scratch = scratch;
    m->scratch_frames = V2D_MUSIC_DECODE_CHUNK;
    m->volume = 1.0f;
    m->pitch = 1.0f;
    m->pan = 0.0f;
    m->shared.ring = ring;
    m->shared.capacity_frames = V2D_MUSIC_RING_BYTES / ((uint32_t)dec.channels * 2u);
    m->shared.rate = dec.rate;
    m->shared.total_frames = dec.total_frames;
    m->shared.channels = (int)dec.channels;
    m->shared.format = V2D_SAMPLE_S16;
    m->shared.state = V2D_MUSIC_STOPPED;
    m->shared.looping = 1;
    m->shared.eof = 0;
    m->shared.epoch = 1;
    m->shared.epoch_ack = 0;
    m->shared.seek_pos = 0;
    m->shared.write_pos = 0;
    m->shared.read_pos = 0;
    m->shared.frames_played = 0;
    m->shared.primed = 0;
    m->shared.underruns = 0;
    m->shared.decode_errors = 0;
    s.music_mixer_epoch[slot] = 0;
    music_mem_add(m->compressed_size + (uint32_t)V2D_MUSIC_DECODE_CHUNK * 2u * 2u);

    uint32_t handle = audio_handle_make(V2D_HANDLE_TYPE_MUSIC, slot, gen);
    out.stream.buffer = (rAudioBuffer *)(uintptr_t)handle;
    out.stream.processor = NULL;
    out.stream.sampleRate = dec.rate;
    out.stream.sampleSize = 16;
    out.stream.channels = dec.channels;
    out.frameCount = dec.total_frames;
    out.looping = true;
    out.ctxType = dec.type;
    out.ctxData = (void *)(uintptr_t)handle;
    audio_log(LOG_INFO, "MUSIC: loaded type=%d rate=%u ch=%u frames=%u compressed=%u bytes",
              dec.type, dec.rate, dec.channels, dec.total_frames, (unsigned)m->compressed_size);
    return out;
}

Music LoadMusicStreamFromMemory(const char *fileType, const unsigned char *data, int dataSize)
{
    Music out;
    memset(&out, 0, sizeof(out));
    if (!fileType || !data || dataSize <= 0) return out;
    if ((uint32_t)dataSize > V2D_MUSIC_MAX_COMPRESSED) {
        audio_log(LOG_WARNING, "MUSIC: compressed file too large (%d bytes)", dataSize);
        return out;
    }
    uint8_t *copy = (uint8_t *)malloc((size_t)dataSize);
    if (!copy) return out;
    memcpy(copy, data, (size_t)dataSize);
    return music_load_owned(fileType, copy, dataSize);
}

Music LoadMusicStream(const char *fileName)
{
    Music out;
    memset(&out, 0, sizeof(out));
    if (!fileName || !LoadFileData || !UnloadFileData) {
        audio_log(LOG_WARNING, "MUSIC: LoadMusicStream: file I/O unavailable");
        return out;
    }
    const char *ext = strrchr(fileName, '.');
    int type = v2d__decoder_type_from_ext(ext);
    if (type == V2D_DEC_NONE) {
        audio_log(LOG_WARNING, "MUSIC: [%s] unsupported extension", fileName);
        return out;
    }
    int size = 0;
    unsigned char *data = LoadFileData(fileName, &size);
    if (!data || size <= 0) {
        audio_log(LOG_WARNING, "MUSIC: [%s] failed to read file", fileName);
        if (data) UnloadFileData(data);
        return out;
    }
    /* LoadFileData returns malloc'd memory (v2d_vita_file.c / host stub), so the
     * buffer is adopted by the stream and freed with free(). */
    return music_load_owned(ext, data, size);
}

bool IsMusicValid(Music music)
{
    V2dMusicSlot *m = music_from_handle(music, NULL, NULL);
    if (!m) return false;
    return m->shared.total_frames > 0 && music.stream.sampleRate > 0 &&
           music.stream.sampleSize > 0 && music.stream.channels > 0 && music.frameCount > 0;
}

void PlayMusicStream(Music music)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dMusicSlot *m = music_from_handle(music, &slot, &gen);
    if (!m) return;
    V2dMusicShared *ms = &m->shared;
    int st = __atomic_load_n(&ms->state, __ATOMIC_RELAXED);
    if (st == V2D_MUSIC_PLAYING) return;
    if (st == V2D_MUSIC_PAUSED) {
        __atomic_store_n(&ms->state, V2D_MUSIC_PLAYING, __ATOMIC_RELAXED);
        audio_send(CMD_MUSIC_RESUME, slot, gen, 0.0f);
        return;
    }
    __atomic_store_n(&ms->frames_played, 0ull, __ATOMIC_RELAXED);
    __atomic_store_n(&ms->state, V2D_MUSIC_PLAYING, __ATOMIC_RELAXED);
    music_cmd_send(MCMD_REWIND, slot, gen, 0);
    audio_send(CMD_MUSIC_PLAY, slot, gen, 0.0f);
}

void PauseMusicStream(Music music)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dMusicSlot *m = music_from_handle(music, &slot, &gen);
    if (!m) return;
    if (__atomic_load_n(&m->shared.state, __ATOMIC_RELAXED) != V2D_MUSIC_PLAYING) return;
    __atomic_store_n(&m->shared.state, V2D_MUSIC_PAUSED, __ATOMIC_RELAXED);
    audio_send(CMD_MUSIC_PAUSE, slot, gen, 0.0f);
}

void ResumeMusicStream(Music music)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dMusicSlot *m = music_from_handle(music, &slot, &gen);
    if (!m) return;
    if (__atomic_load_n(&m->shared.state, __ATOMIC_RELAXED) != V2D_MUSIC_PAUSED) return;
    __atomic_store_n(&m->shared.state, V2D_MUSIC_PLAYING, __ATOMIC_RELAXED);
    audio_send(CMD_MUSIC_RESUME, slot, gen, 0.0f);
}

void StopMusicStream(Music music)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dMusicSlot *m = music_from_handle(music, &slot, &gen);
    if (!m) return;
    __atomic_store_n(&m->shared.state, V2D_MUSIC_STOPPED, __ATOMIC_RELAXED);
    __atomic_store_n(&m->shared.frames_played, 0ull, __ATOMIC_RELAXED);
    audio_send(CMD_MUSIC_STOP, slot, gen, 0.0f);
    music_cmd_send(MCMD_REWIND, slot, gen, 0);
}

bool IsMusicStreamPlaying(Music music)
{
    V2dMusicSlot *m = music_from_handle(music, NULL, NULL);
    if (!m) return false;
    return __atomic_load_n(&m->shared.state, __ATOMIC_RELAXED) == V2D_MUSIC_PLAYING;
}

void SeekMusicStream(Music music, float position)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dMusicSlot *m = music_from_handle(music, &slot, &gen);
    if (!m) return;
    if (position < 0.0f) position = 0.0f;
    double f = (double)position * (double)m->shared.rate;
    if (f >= (double)m->shared.total_frames) f = (double)m->shared.total_frames;
    uint32_t frame = (uint32_t)f;
    music_cmd_send(MCMD_SEEK, slot, gen, frame);
    __atomic_store_n(&m->shared.frames_played, (uint64_t)frame, __ATOMIC_RELAXED);
}

static void set_music_volume_impl(int slot, uint16_t gen, V2dMusicSlot *m, float volume)
{
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    m->volume = volume;
    audio_send(CMD_MUSIC_SET_VOLUME, slot, gen, volume);
}

void SetMusicVolume(Music music, float volume)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dMusicSlot *m = music_from_handle(music, &slot, &gen);
    if (!m) return;
    set_music_volume_impl(slot, gen, m, volume);
}

void SetMusicPitch(Music music, float pitch)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dMusicSlot *m = music_from_handle(music, &slot, &gen);
    if (!m || pitch <= 0.0f) return;
    if (pitch < 0.01f) pitch = 0.01f;
    if (pitch > 8.0f) pitch = 8.0f;
    m->pitch = pitch;
    audio_send(CMD_MUSIC_SET_PITCH, slot, gen, pitch);
}

void SetMusicPan(Music music, float pan)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dMusicSlot *m = music_from_handle(music, &slot, &gen);
    if (!m) return;
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    m->pan = pan;
    audio_send(CMD_MUSIC_SET_PAN, slot, gen, pan);
}

void UpdateMusicStream(Music music)
{
    V2dMusicSlot *m = music_from_handle(music, NULL, NULL);
    if (!m) return;
    __atomic_store_n(&m->shared.looping, music.looping ? 1 : 0, __ATOMIC_RELAXED);
}

float GetMusicTimeLength(Music music)
{
    V2dMusicSlot *m = music_from_handle(music, NULL, NULL);
    if (!m || m->shared.rate == 0) return 0.0f;
    return (float)m->shared.total_frames / (float)m->shared.rate;
}

float GetMusicTimePlayed(Music music)
{
    V2dMusicSlot *m = music_from_handle(music, NULL, NULL);
    if (!m || m->shared.rate == 0) return 0.0f;
    uint64_t fp = __atomic_load_n(&m->shared.frames_played, __ATOMIC_RELAXED);
    return (float)fp / (float)m->shared.rate;
}

void UnloadMusicStream(Music music)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dMusicSlot *m = music_from_handle(music, &slot, &gen);
    if (!m) return;
    __atomic_store_n(&m->shared.state, V2D_MUSIC_STOPPED, __ATOMIC_RELAXED);
    m->alive = 0;
    m->mix_freed = 0;
    m->decode_closed = 0;
    audio_send(CMD_MUSIC_FREE, slot, gen, 0.0f);
    music_cmd_send(MCMD_UNLOAD, slot, gen, 0);

    if (s.threaded) {
        int waited = 0;
        while ((!m->decode_closed || !m->mix_freed) && waited < 100) {
            if (s_ops && s_ops->sleep_ms) s_ops->sleep_ms(s_ops->ctx, 1);
            else break;
            waited++;
        }
        if (!m->decode_closed || !m->mix_freed) {
            audio_log(LOG_WARNING, "MUSIC: UnloadMusicStream: ack timeout; freeing anyway");
        }
    } else {
        v2d__audio_process_commands();
        v2d__audio_music_service();
    }

    if (m->dec.type) v2d__decoder_close(&m->dec);
    s.music_underruns_total += __atomic_load_n(&m->shared.underruns, __ATOMIC_RELAXED);
    s.music_decode_errors_total += __atomic_load_n(&m->shared.decode_errors, __ATOMIC_RELAXED);
    uint32_t mbytes = m->compressed_size + (uint32_t)V2D_MUSIC_DECODE_CHUNK * 2u * 2u;
    if (s.music_mem_used >= mbytes) s.music_mem_used -= mbytes;
    else s.music_mem_used = 0;
    if (m->shared.ring) heap_free(&s.heap, m->shared.ring);
    free(m->compressed);
    free(m->scratch);
    memset(m, 0, sizeof(*m));
    s.music_mixer_epoch[slot] = 0;
}

/* ---- audio streams (S13) ---- */

static uint32_t stream_next_pow2(uint32_t v)
{
    uint32_t p = 1u;
    while (p < v && p < 0x80000000u) p <<= 1;
    return p;
}

static V2dAudioStreamSlot *stream_from_handle(AudioStream stream, int *slot_out,
                                              uint16_t *gen_out)
{
    int slot = 0;
    uint16_t gen = 0;
    if (!audio_handle_parse((uintptr_t)stream.buffer, V2D_HANDLE_TYPE_STREAM, &slot, &gen))
        return NULL;
    if (slot < 0 || slot >= V2D_AUDIO_MAX_STREAMS) return NULL;
    V2dAudioStreamSlot *sl = &s.streams[slot];
    if (!sl->used || !sl->alive || sl->gen != gen) return NULL;
    if (slot_out) *slot_out = slot;
    if (gen_out) *gen_out = gen;
    return sl;
}

AudioStream LoadAudioStream(unsigned int sampleRate, unsigned int sampleSize,
                            unsigned int channels)
{
    AudioStream out;
    memset(&out, 0, sizeof(out));
    if (!s.attached) {
        audio_log(LOG_WARNING, "STREAM: LoadAudioStream: audio core not initialized (InitAudioDevice)");
        return out;
    }
    if (sampleRate == 0 || (channels != 1 && channels != 2)) {
        audio_log(LOG_WARNING, "STREAM: unsupported parameters (rate=%u ch=%u)", sampleRate, channels);
        return out;
    }
    int format = V2D_SAMPLE_S16;
    uint8_t bps = 2;
    if (sampleSize == 8) {
        format = V2D_SAMPLE_U8;
        bps = 1;
    } else if (sampleSize == 16) {
        format = V2D_SAMPLE_S16;
        bps = 2;
    } else if (sampleSize == 32) {
        format = V2D_SAMPLE_F32;
        bps = 4;
    } else {
        audio_log(LOG_WARNING, "STREAM: unsupported sample size %u (8/16/32-bit only)", sampleSize);
        return out;
    }
    int slot = -1;
    for (int i = 0; i < V2D_AUDIO_MAX_STREAMS; i++) {
        if (!s.streams[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        audio_log(LOG_WARNING, "STREAM: stream registry full (%d slots)", V2D_AUDIO_MAX_STREAMS);
        return out;
    }
    uint32_t chunk = (uint32_t)g_stream_buffer_default;
    if (chunk == 0u) chunk = V2D_AUDIO_STREAM_DEFAULT_CHUNK;
    uint32_t want = chunk * 4u;
    if (want < V2D_AUDIO_STREAM_MIN_RING) want = V2D_AUDIO_STREAM_MIN_RING;
    uint32_t capacity = stream_next_pow2(want);
    size_t bytes = (size_t)capacity * channels * bps;
    int16_t *ring = (int16_t *)heap_alloc(&s.heap, bytes);
    if (!ring) {
        audio_log(LOG_WARNING, "STREAM: audio memory full (%u bytes requested, %u used)",
                  (unsigned int)bytes, (unsigned int)heap_used(&s.heap));
        return out;
    }
    V2dAudioStreamSlot *sl = &s.streams[slot];
    memset(sl, 0, sizeof(*sl));
    uint16_t gen = s.stream_gen_next[slot];
    gen++;
    if (gen == 0) gen = 1;
    s.stream_gen_next[slot] = gen;
    sl->used = 1;
    sl->alive = 1;
    sl->gen = gen;
    sl->ring = ring;
    sl->capacity_frames = capacity;
    sl->chunk_frames = chunk;
    sl->format = format;
    sl->bytes_per_sample = bps;
    sl->volume = 1.0f;
    sl->pitch = 1.0f;
    sl->pan = 0.0f;
    sl->shared.ring = ring;
    sl->shared.capacity_frames = capacity;
    sl->shared.rate = sampleRate;
    sl->shared.total_frames = 0;
    sl->shared.channels = (int)channels;
    sl->shared.format = format;
    sl->shared.state = V2D_MUSIC_STOPPED;
    sl->shared.looping = 0;
    sl->shared.eof = 0;
    sl->shared.primed = 0;

    uint32_t handle = audio_handle_make(V2D_HANDLE_TYPE_STREAM, slot, gen);
    out.buffer = (rAudioBuffer *)(uintptr_t)handle;
    out.processor = NULL;
    out.sampleRate = sampleRate;
    out.sampleSize = sampleSize;
    out.channels = channels;
    audio_log(LOG_INFO, "STREAM: loaded rate=%u size=%u ch=%u chunk=%u ring_frames=%u bytes=%u",
              sampleRate, sampleSize, channels, chunk, capacity, (unsigned int)bytes);
    return out;
}

bool IsAudioStreamValid(AudioStream stream)
{
    return stream_from_handle(stream, NULL, NULL) != NULL;
}

bool IsAudioStreamProcessed(AudioStream stream)
{
    V2dAudioStreamSlot *sl = stream_from_handle(stream, NULL, NULL);
    if (!sl) return false;
    if (__atomic_load_n(&sl->has_callback, __ATOMIC_ACQUIRE)) return false;
    uint64_t w = __atomic_load_n(&sl->shared.write_pos, __ATOMIC_RELAXED);
    uint64_t r = __atomic_load_n(&sl->shared.read_pos, __ATOMIC_ACQUIRE);
    uint64_t used = (w > r) ? (w - r) : 0ull;
    if (used > sl->capacity_frames) used = sl->capacity_frames;
    return (sl->capacity_frames - used) >= sl->chunk_frames;
}

void UpdateAudioStream(AudioStream stream, const void *data, int frameCount)
{
    V2dAudioStreamSlot *sl = stream_from_handle(stream, NULL, NULL);
    if (!sl || !data || frameCount <= 0) return;
    if (__atomic_load_n(&sl->has_callback, __ATOMIC_ACQUIRE)) return;
    uint64_t w = __atomic_load_n(&sl->shared.write_pos, __ATOMIC_RELAXED);
    uint64_t r = __atomic_load_n(&sl->shared.read_pos, __ATOMIC_ACQUIRE);
    uint64_t used = (w > r) ? (w - r) : 0ull;
    if (used > sl->capacity_frames) used = sl->capacity_frames;
    uint64_t freef = sl->capacity_frames - used;
    uint32_t n = (uint32_t)frameCount;
    if ((uint64_t)n > freef) n = (uint32_t)freef;
    if (n > 0u) {
        uint32_t ch = (uint32_t)sl->shared.channels;
        uint32_t bps = sl->bytes_per_sample ? sl->bytes_per_sample : 2u;
        size_t fb = (size_t)ch * bps;
        uint32_t mask = sl->capacity_frames - 1u;
        uint32_t start = (uint32_t)(w & (uint64_t)mask);
        uint32_t first = sl->capacity_frames - start;
        if (first > n) first = n;
        const uint8_t *src = (const uint8_t *)data;
        uint8_t *ring = (uint8_t *)sl->ring;
        memcpy(&ring[(size_t)start * fb], src, (size_t)first * fb);
        if (n > first) {
            memcpy(&ring[0], src + (size_t)first * fb, (size_t)(n - first) * fb);
        }
        __atomic_store_n(&sl->shared.write_pos, w + (uint64_t)n, __ATOMIC_RELEASE);
        __atomic_store_n(&sl->shared.primed, 1, __ATOMIC_RELAXED);
    }
}

void PlayAudioStream(AudioStream stream)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioStreamSlot *sl = stream_from_handle(stream, &slot, &gen);
    if (!sl) return;
    int st = __atomic_load_n(&sl->shared.state, __ATOMIC_RELAXED);
    if (st == V2D_MUSIC_PLAYING) return;
    if (st == V2D_MUSIC_PAUSED) {
        __atomic_store_n(&sl->shared.state, V2D_MUSIC_PLAYING, __ATOMIC_RELAXED);
        audio_send(CMD_STREAM_RESUME, slot, gen, 0.0f);
        return;
    }
    __atomic_store_n(&sl->shared.state, V2D_MUSIC_PLAYING, __ATOMIC_RELAXED);
    audio_send(CMD_STREAM_PLAY, slot, gen, 0.0f);
}

void PauseAudioStream(AudioStream stream)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioStreamSlot *sl = stream_from_handle(stream, &slot, &gen);
    if (!sl) return;
    if (__atomic_load_n(&sl->shared.state, __ATOMIC_RELAXED) != V2D_MUSIC_PLAYING) return;
    __atomic_store_n(&sl->shared.state, V2D_MUSIC_PAUSED, __ATOMIC_RELAXED);
    audio_send(CMD_STREAM_PAUSE, slot, gen, 0.0f);
}

void ResumeAudioStream(AudioStream stream)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioStreamSlot *sl = stream_from_handle(stream, &slot, &gen);
    if (!sl) return;
    if (__atomic_load_n(&sl->shared.state, __ATOMIC_RELAXED) != V2D_MUSIC_PAUSED) return;
    __atomic_store_n(&sl->shared.state, V2D_MUSIC_PLAYING, __ATOMIC_RELAXED);
    audio_send(CMD_STREAM_RESUME, slot, gen, 0.0f);
}

bool IsAudioStreamPlaying(AudioStream stream)
{
    V2dAudioStreamSlot *sl = stream_from_handle(stream, NULL, NULL);
    if (!sl) return false;
    return __atomic_load_n(&sl->shared.state, __ATOMIC_RELAXED) == V2D_MUSIC_PLAYING;
}

static void stream_wait_ack(uint32_t target)
{
    if (!s.threaded) return;
    int waited = 0;
    while (__atomic_load_n(&s.stream_stop_ack, __ATOMIC_SEQ_CST) < target && waited < 50) {
        if (s_ops && s_ops->sleep_ms) s_ops->sleep_ms(s_ops->ctx, 1);
        else break;
        waited++;
    }
    if (__atomic_load_n(&s.stream_stop_ack, __ATOMIC_SEQ_CST) < target) {
        audio_log(LOG_WARNING, "STREAM: mixer ack timeout; continuing");
    }
}

void StopAudioStream(AudioStream stream)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioStreamSlot *sl = stream_from_handle(stream, &slot, &gen);
    if (!sl) return;
    __atomic_store_n(&sl->shared.state, V2D_MUSIC_STOPPED, __ATOMIC_RELAXED);
    if (s.attached) {
        uint32_t target = __atomic_add_fetch(&s.stream_stop_pending, 1u, __ATOMIC_SEQ_CST);
        audio_send(CMD_STREAM_STOP, slot, gen, 0.0f);
        stream_wait_ack(target);
    }
    __atomic_store_n(&sl->shared.write_pos, 0ull, __ATOMIC_RELAXED);
    __atomic_store_n(&sl->shared.read_pos, 0ull, __ATOMIC_RELAXED);
    __atomic_store_n(&sl->shared.frames_played, 0ull, __ATOMIC_RELAXED);
    __atomic_store_n(&sl->shared.primed, 0, __ATOMIC_RELAXED);
}

void SetAudioStreamVolume(AudioStream stream, float volume)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioStreamSlot *sl = stream_from_handle(stream, &slot, &gen);
    if (!sl) return;
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    sl->volume = volume;
    audio_send(CMD_STREAM_SET_VOLUME, slot, gen, volume);
}

void SetAudioStreamPitch(AudioStream stream, float pitch)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioStreamSlot *sl = stream_from_handle(stream, &slot, &gen);
    if (!sl || pitch <= 0.0f) return;
    if (pitch < 0.01f) pitch = 0.01f;
    if (pitch > 8.0f) pitch = 8.0f;
    sl->pitch = pitch;
    audio_send(CMD_STREAM_SET_PITCH, slot, gen, pitch);
}

void SetAudioStreamPan(AudioStream stream, float pan)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioStreamSlot *sl = stream_from_handle(stream, &slot, &gen);
    if (!sl) return;
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    sl->pan = pan;
    audio_send(CMD_STREAM_SET_PAN, slot, gen, pan);
}

void SetAudioStreamBufferSizeDefault(int size)
{
    if (size < 1) return;
    if (size > 65536) size = 65536;
    g_stream_buffer_default = size;
}

void SetAudioStreamCallback(AudioStream stream, AudioCallback callback)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioStreamSlot *sl = stream_from_handle(stream, &slot, &gen);
    if (!sl || !s.attached) return;
    uint32_t target = __atomic_add_fetch(&s.ctrl_pending, 1u, __ATOMIC_SEQ_CST);
    audio_send_ptr(CMD_STREAM_SET_CALLBACK, slot, gen, 0.0f, (uintptr_t)callback);
    audio_ctrl_wait(target, "SetAudioStreamCallback");
}

static int processor_source_from_stream(AudioStream stream)
{
    uintptr_t h = (uintptr_t)stream.buffer;
    int slot = 0;
    uint16_t gen = 0;
    if (audio_handle_parse(h, V2D_HANDLE_TYPE_STREAM, &slot, &gen) && slot >= 0 &&
        slot < V2D_AUDIO_MAX_STREAMS) {
        V2dAudioStreamSlot *sl = &s.streams[slot];
        if (sl->used && sl->alive && sl->gen == gen) return V2D_MIX_SRC_STREAM_BASE + slot;
    }
    if (audio_handle_parse(h, V2D_HANDLE_TYPE_MUSIC, &slot, &gen) && slot >= 0 &&
        slot < V2D_AUDIO_MAX_MUSIC) {
        V2dMusicSlot *m = &s.music[slot];
        if (m->used && m->alive && m->gen == gen) return V2D_MIX_SRC_MUSIC_BASE + slot;
    }
    if (audio_handle_parse(h, V2D_HANDLE_TYPE_SOUND, &slot, &gen) && slot >= 0 &&
        slot < V2D_AUDIO_MAX_SOUNDS) {
        V2dAudioSound *snd = &s.sounds[slot];
        if (snd->used && snd->alive && snd->gen == gen) return slot;
    }
    return -1;
}

void AttachAudioStreamProcessor(AudioStream stream, AudioCallback processor)
{
    if (!processor) return;
    int source = processor_source_from_stream(stream);
    if (source < 0) {
        audio_log(LOG_WARNING, "AUDIO: AttachAudioStreamProcessor: invalid stream");
        return;
    }
    if (!s.attached) return;
    uint32_t target = __atomic_add_fetch(&s.ctrl_pending, 1u, __ATOMIC_SEQ_CST);
    audio_send_ptr(CMD_PROC_ATTACH, source, 0, 0.0f, (uintptr_t)processor);
    audio_ctrl_wait(target, "AttachAudioStreamProcessor");
}

void DetachAudioStreamProcessor(AudioStream stream, AudioCallback processor)
{
    if (!processor) return;
    int source = processor_source_from_stream(stream);
    if (source < 0) {
        audio_log(LOG_WARNING, "AUDIO: DetachAudioStreamProcessor: invalid stream");
        return;
    }
    if (!s.attached) return;
    uint32_t target = __atomic_add_fetch(&s.ctrl_pending, 1u, __ATOMIC_SEQ_CST);
    audio_send_ptr(CMD_PROC_DETACH, source, 0, 0.0f, (uintptr_t)processor);
    audio_ctrl_wait(target, "DetachAudioStreamProcessor");
}

void AttachAudioMixedProcessor(AudioCallback processor)
{
    if (!processor || !s.attached) return;
    uint32_t target = __atomic_add_fetch(&s.ctrl_pending, 1u, __ATOMIC_SEQ_CST);
    audio_send_ptr(CMD_MIXED_ATTACH, 0, 0, 0.0f, (uintptr_t)processor);
    audio_ctrl_wait(target, "AttachAudioMixedProcessor");
}

void DetachAudioMixedProcessor(AudioCallback processor)
{
    if (!processor || !s.attached) return;
    uint32_t target = __atomic_add_fetch(&s.ctrl_pending, 1u, __ATOMIC_SEQ_CST);
    audio_send_ptr(CMD_MIXED_DETACH, 0, 0, 0.0f, (uintptr_t)processor);
    audio_ctrl_wait(target, "DetachAudioMixedProcessor");
}

void UnloadAudioStream(AudioStream stream)
{
    int slot = -1;
    uint16_t gen = 0;
    V2dAudioStreamSlot *sl = stream_from_handle(stream, &slot, &gen);
    if (!sl) return;
    sl->alive = 0;
    __atomic_store_n(&sl->shared.state, V2D_MUSIC_STOPPED, __ATOMIC_RELAXED);
    if (s.attached) {
        uint32_t target = __atomic_add_fetch(&s.stream_stop_pending, 1u, __ATOMIC_SEQ_CST);
        audio_send(CMD_STREAM_FREE, slot, gen, 0.0f);
        stream_wait_ack(target);
    }
    s.stream_underruns_total += __atomic_load_n(&sl->shared.underruns, __ATOMIC_RELAXED);
    if (sl->ring) heap_free(&s.heap, sl->ring);
    uint16_t keep_gen = sl->gen;
    memset(sl, 0, sizeof(*sl));
    sl->gen = keep_gen;
    s.stream_gen_next[slot] = keep_gen;
}

/* ---- device API ---- */

void SetAudioPoolSize(unsigned int bytes)
{
    if (!s.pool_logged) {
        s.pool_logged = 1;
        audio_log(LOG_INFO,
                  "AUDIO: SetAudioPoolSize(%u) ignored (v2d uses a fixed audio heap block)",
                  bytes);
    }
}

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
    audio_log(LOG_INFO, "music: live=%u underruns=%u decode_errors=%u mem=%u/%u", st.music_live,
              st.music_underruns, st.decode_errors, st.music_mem_used, st.music_mem_peak);
    audio_log(LOG_INFO, "streams: live=%u underruns=%u mem=%u/%u", st.streams_live,
              st.stream_underruns, st.mem_used, st.mem_peak);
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
    out->clipped = (unsigned int)s.mixer.clipped;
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
    out->music_live = 0;
    out->music_underruns = s.music_underruns_total;
    out->decode_errors = s.music_decode_errors_total;
    for (int i = 0; i < V2D_AUDIO_MAX_MUSIC; i++) {
        V2dMusicSlot *m = &s.music[i];
        if (!m->used || !m->alive) continue;
        out->music_live++;
        out->music_underruns += __atomic_load_n(&m->shared.underruns, __ATOMIC_RELAXED);
        out->decode_errors += __atomic_load_n(&m->shared.decode_errors, __ATOMIC_RELAXED);
    }
    out->music_mem_used = s.music_mem_used;
    out->music_mem_peak = s.music_mem_peak;
    out->streams_live = 0;
    out->stream_underruns = s.stream_underruns_total;
    for (int i = 0; i < V2D_AUDIO_MAX_STREAMS; i++) {
        V2dAudioStreamSlot *sl = &s.streams[i];
        if (!sl->used || !sl->alive) continue;
        out->streams_live++;
        out->stream_underruns += __atomic_load_n(&sl->shared.underruns, __ATOMIC_RELAXED);
    }
}
