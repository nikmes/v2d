#include "v2d_decoder.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "dr_wav.h"
#include "dr_mp3.h"
#include "v2d_stbvorbis.h"
#define QOA_IMPLEMENTATION
#define QOA_NO_STDIO
#include "qoa.h"

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));

static void dec_log(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

static int ext_is(const char *ext, const char *want)
{
    if (!ext) return 0;
    char a[8], b[8];
    size_t n = strlen(ext);
    size_t m = strlen(want);
    if (n >= sizeof(a) || m >= sizeof(b)) return 0;
    for (size_t i = 0; i <= n; i++) {
        char c = ext[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        a[i] = c;
    }
    for (size_t i = 0; i <= m; i++) b[i] = want[i];
    return strcmp(a, b) == 0;
}

int v2d__decoder_type_from_ext(const char *ext)
{
    if (ext_is(ext, ".wav")) return V2D_DEC_WAV;
    if (ext_is(ext, ".ogg")) return V2D_DEC_OGG;
    if (ext_is(ext, ".mp3")) return V2D_DEC_MP3;
    if (ext_is(ext, ".qoa")) return V2D_DEC_QOA;
    return V2D_DEC_NONE;
}

/* ---- QOA memory decoder (frame-granular seek, S16 output) ---- */

typedef struct V2dQoaCtx {
    qoa_desc desc;
    const uint8_t *data;
    int size;
    uint32_t first_frame_pos;
    uint32_t frame_size;
    uint32_t frame_index;
    int16_t *frame_pcm;
    uint32_t frame_len;
    uint32_t frame_pos;
    uint32_t loaded_index;
    int frame_loaded;
} V2dQoaCtx;

int v2d__decoder_open(V2dDecoder *dec, const char *ext, const uint8_t *data, int size)
{
    if (!dec) return -1;
    memset(dec, 0, sizeof(*dec));
    if (!data || size <= 0) return -1;
    int type = v2d__decoder_type_from_ext(ext);
    if (type == V2D_DEC_NONE) {
        dec_log(LOG_WARNING, "DECODER: unsupported extension '%s'", ext ? ext : "?");
        return -1;
    }
    dec->type = type;
    switch (type) {
    case V2D_DEC_WAV: {
        drwav *w = (drwav *)calloc(1, sizeof(*w));
        if (!w) return -1;
        if (!drwav_init_memory(w, data, (size_t)size, NULL)) {
            dec_log(LOG_WARNING, "DECODER: WAV init failed");
            free(w);
            memset(dec, 0, sizeof(*dec));
            return -1;
        }
        if (w->channels < 1 || w->channels > 2 || w->sampleRate == 0 ||
            w->totalPCMFrameCount == 0 || w->totalPCMFrameCount > 0x7FFFFFFFull) {
            dec_log(LOG_WARNING, "DECODER: WAV unsupported parameters (ch=%u rate=%u frames=%llu)",
                    w->channels, w->sampleRate, (unsigned long long)w->totalPCMFrameCount);
            drwav_uninit(w);
            free(w);
            memset(dec, 0, sizeof(*dec));
            return -1;
        }
        dec->ctx = w;
        dec->rate = w->sampleRate;
        dec->channels = w->channels;
        dec->total_frames = (uint32_t)w->totalPCMFrameCount;
        return 0;
    }
    case V2D_DEC_OGG: {
        int err = 0;
        stb_vorbis *v = stb_vorbis_open_memory(data, size, &err, NULL);
        if (!v) {
            dec_log(LOG_WARNING, "DECODER: OGG open failed (error %d)", err);
            memset(dec, 0, sizeof(*dec));
            return -1;
        }
        stb_vorbis_info info = stb_vorbis_get_info(v);
        unsigned int frames = stb_vorbis_stream_length_in_samples(v);
        if (info.channels < 1 || info.channels > 2 || info.sample_rate == 0 || frames == 0) {
            dec_log(LOG_WARNING, "DECODER: OGG unsupported parameters (ch=%d rate=%u frames=%u)",
                    info.channels, info.sample_rate, frames);
            stb_vorbis_close(v);
            memset(dec, 0, sizeof(*dec));
            return -1;
        }
        dec->ctx = v;
        dec->rate = info.sample_rate;
        dec->channels = (uint32_t)info.channels;
        dec->total_frames = frames;
        return 0;
    }
    case V2D_DEC_MP3: {
        drmp3 *m = (drmp3 *)calloc(1, sizeof(*m));
        if (!m) return -1;
        if (!drmp3_init_memory(m, data, (size_t)size, NULL)) {
            dec_log(LOG_WARNING, "DECODER: MP3 init failed");
            free(m);
            memset(dec, 0, sizeof(*dec));
            return -1;
        }
        drmp3_uint64 frames = drmp3_get_pcm_frame_count(m);
        if (m->channels < 1 || m->channels > 2 || m->sampleRate == 0 || frames == 0 ||
            frames > 0x7FFFFFFFull) {
            dec_log(LOG_WARNING, "DECODER: MP3 unsupported parameters (ch=%u rate=%u frames=%llu)",
                    m->channels, m->sampleRate, (unsigned long long)frames);
            drmp3_uninit(m);
            free(m);
            memset(dec, 0, sizeof(*dec));
            return -1;
        }
        dec->ctx = m;
        dec->rate = m->sampleRate;
        dec->channels = m->channels;
        dec->total_frames = (uint32_t)frames;
        return 0;
    }
    case V2D_DEC_QOA: {
        qoa_desc q;
        memset(&q, 0, sizeof(q));
        if (size < QOA_MIN_FILESIZE) {
            dec_log(LOG_WARNING, "DECODER: QOA too small");
            memset(dec, 0, sizeof(*dec));
            return -1;
        }
        unsigned int first = qoa_decode_header(data, QOA_MIN_FILESIZE, &q);
        if (first == 0 || q.channels < 1 || q.channels > 2 || q.samplerate == 0 ||
            q.samples == 0 || q.samples > 0x7FFFFFFFu) {
            dec_log(LOG_WARNING, "DECODER: QOA header invalid");
            memset(dec, 0, sizeof(*dec));
            return -1;
        }
        V2dQoaCtx *qc = (V2dQoaCtx *)calloc(1, sizeof(*qc));
        if (!qc) {
            memset(dec, 0, sizeof(*dec));
            return -1;
        }
        qc->frame_pcm = (int16_t *)calloc((size_t)QOA_FRAME_LEN * q.channels, sizeof(int16_t));
        if (!qc->frame_pcm) {
            free(qc);
            memset(dec, 0, sizeof(*dec));
            return -1;
        }
        qc->desc = q;
        qc->data = data;
        qc->size = size;
        qc->first_frame_pos = first;
        qc->frame_size = qoa_max_frame_size(&q);
        qc->loaded_index = 0xFFFFFFFFu;
        dec->ctx = qc;
        dec->rate = q.samplerate;
        dec->channels = q.channels;
        dec->total_frames = q.samples;
        return 0;
    }
    default:
        return -1;
    }
}

int v2d__decoder_read(V2dDecoder *dec, int16_t *out, int frames)
{
    if (!dec || !out || frames <= 0) return 0;
    switch (dec->type) {
    case V2D_DEC_WAV: {
        drwav *w = (drwav *)dec->ctx;
        drwav_uint64 got = drwav_read_pcm_frames_s16(w, (drwav_uint64)frames, out);
        dec->position += (uint32_t)got;
        if (got > (drwav_uint64)frames) got = (drwav_uint64)frames;
        return (int)got;
    }
    case V2D_DEC_OGG: {
        stb_vorbis *v = (stb_vorbis *)dec->ctx;
        int got = stb_vorbis_get_samples_short_interleaved(v, (int)dec->channels, out,
                                                           frames * (int)dec->channels);
        if (got < 0) return -1;
        if (got > frames) got = frames;
        dec->position += (uint32_t)got;
        return got;
    }
    case V2D_DEC_MP3: {
        drmp3 *m = (drmp3 *)dec->ctx;
        drmp3_uint64 got = drmp3_read_pcm_frames_s16(m, (drmp3_uint64)frames, out);
        if (got > (drmp3_uint64)frames) got = (drmp3_uint64)frames;
        dec->position += (uint32_t)got;
        return (int)got;
    }
    case V2D_DEC_QOA: {
        V2dQoaCtx *qc = (V2dQoaCtx *)dec->ctx;
        int total_out = 0;
        while (total_out < frames) {
            if (!qc->frame_loaded || qc->frame_pos >= qc->frame_len) {
                if (dec->position >= dec->total_frames) break;
                if (qc->frame_pos >= qc->frame_len && qc->frame_loaded) qc->frame_index++;
                uint32_t idx = qc->frame_index;
                uint64_t off = (uint64_t)qc->first_frame_pos + (uint64_t)idx * qc->frame_size;
                if (off >= (uint64_t)qc->size) break;
                uint32_t avail = (uint32_t)((uint64_t)qc->size - off);
                if (avail > qc->frame_size) avail = qc->frame_size;
                unsigned int flen = 0;
                uint32_t consumed = qoa_decode_frame(qc->data + off, avail, &qc->desc,
                                                     qc->frame_pcm, &flen);
                if (consumed == 0 || flen == 0) {
                    dec_log(LOG_WARNING, "DECODER: QOA frame %u decode failed", idx);
                    return -1;
                }
                qc->frame_len = flen;
                qc->frame_pos = 0;
                qc->frame_loaded = 1;
                qc->loaded_index = idx;
            }
            uint32_t next_pos = qc->frame_pos;
            while (total_out < frames && next_pos < qc->frame_len &&
                   dec->position + (uint32_t)total_out < dec->total_frames) {
                const int16_t *src = qc->frame_pcm + (size_t)next_pos * dec->channels;
                int16_t *dst = out + (size_t)total_out * dec->channels;
                for (uint32_t c = 0; c < dec->channels; c++) dst[c] = src[c];
                next_pos++;
                total_out++;
            }
            qc->frame_pos = next_pos;
            if (next_pos >= qc->frame_len && total_out < frames) {
                qc->frame_loaded = 0;
                qc->frame_index = qc->loaded_index + 1;
            }
            if (qc->frame_pos >= qc->frame_len) break;
        }
        dec->position += (uint32_t)total_out;
        return total_out;
    }
    default:
        return -1;
    }
}

int v2d__decoder_seek(V2dDecoder *dec, uint32_t frame, uint32_t *actual)
{
    if (!dec) return -1;
    if (frame > dec->total_frames) frame = dec->total_frames;
    switch (dec->type) {
    case V2D_DEC_WAV: {
        drwav *w = (drwav *)dec->ctx;
        if (!drwav_seek_to_pcm_frame(w, frame)) return -1;
        dec->position = frame;
        if (actual) *actual = frame;
        return 0;
    }
    case V2D_DEC_OGG: {
        stb_vorbis *v = (stb_vorbis *)dec->ctx;
        if (!stb_vorbis_seek(v, frame)) return -1;
        dec->position = frame;
        if (actual) *actual = frame;
        return 0;
    }
    case V2D_DEC_MP3: {
        drmp3 *m = (drmp3 *)dec->ctx;
        if (!drmp3_seek_to_pcm_frame(m, frame)) return -1;
        dec->position = frame;
        if (actual) *actual = frame;
        return 0;
    }
    case V2D_DEC_QOA: {
        V2dQoaCtx *qc = (V2dQoaCtx *)dec->ctx;
        uint32_t idx = frame / QOA_FRAME_LEN;
        uint32_t pos = idx * QOA_FRAME_LEN;
        if (pos > dec->total_frames) pos = dec->total_frames;
        qc->frame_index = idx;
        qc->frame_loaded = 0;
        qc->frame_pos = 0;
        qc->frame_len = 0;
        dec->position = pos;
        if (actual) *actual = pos;
        return 0;
    }
    default:
        return -1;
    }
}

void v2d__decoder_close(V2dDecoder *dec)
{
    if (!dec || !dec->ctx) return;
    switch (dec->type) {
    case V2D_DEC_WAV: {
        drwav *w = (drwav *)dec->ctx;
        drwav_uninit(w);
        free(w);
        break;
    }
    case V2D_DEC_OGG:
        stb_vorbis_close((stb_vorbis *)dec->ctx);
        break;
    case V2D_DEC_MP3: {
        drmp3 *m = (drmp3 *)dec->ctx;
        drmp3_uninit(m);
        free(m);
        break;
    }
    case V2D_DEC_QOA: {
        V2dQoaCtx *qc = (V2dQoaCtx *)dec->ctx;
        free(qc->frame_pcm);
        free(qc);
        break;
    }
    default:
        break;
    }
    memset(dec, 0, sizeof(*dec));
}
